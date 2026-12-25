//! The app's own updates, the BetterSPICE way (copy of BetterSPICE `src-tauri/src/update.rs`, 12-21, crates/pa-update):
//! ask the update server for a newer version, download and check it, patch the install, start again. The install's
//! `webapp/` folder is the web app for the unit's SD card, so the same patch updates it; the app then offers to put it
//! on the connected unit. The UI side is ui/src/update/UpdatePanel.tsx.
//!
//! - `update_status() -> {version, platform, root, server, webapp, recovered}`
//! - `update_check({quiet}) -> CheckResult`; quiet: at most one request a day (pa_update::schedule), else always asks
//! - `update_install() -> {restart, message}`: the found update, download (`update://progress`), check, install
//! - `update_cancel()`, `update_restart()`
//! - `webapp_unit({host}) -> {version, files} | null`: the web app on the unit's card
//! - `webapp_push({host}) -> {version}`: put this install's web app on the unit (`update://webapp` progress)
//! - `unit_host() -> string | null`: the unit the app is connected to
//!
//! Settings folder `%APPDATA%/PowerAnalyzer` (update-check.json, updates/ for downloads, update-history.json).
use pa_update::net::{self, CheckResult, Update};
use pa_update::{patch, sign, unit, webapp};
use serde_json::{json, Value};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Mutex, OnceLock};
use tauri::{Emitter, Manager, Runtime};

/// This build's version: the workspace version, or PA_BUILD_VERSION at build time (scripts/package.mjs sets it, with
/// the same value in TAURI_CONFIG, for the update test's version N+1). tauri.conf.json has no version of its own.
pub const VERSION: &str = match option_env!("PA_BUILD_VERSION") {
    Some(v) => v,
    None => env!("CARGO_PKG_VERSION"),
};

/// The exe's own path, taken at the start: once a patch has moved the running file aside, `current_exe` says the new place.
static EXE: OnceLock<PathBuf> = OnceLock::new();
/// This process was started by an update's restart.
static RESTARTED: AtomicBool = AtomicBool::new(false);
/// The unit the app is connected to (set by `connect`), for the web app row.
pub static UNIT_HOST: Mutex<Option<String>> = Mutex::new(None);

#[derive(Default)]
pub struct UpdateState {
    found: Mutex<Option<Update>>,
    cancel: AtomicBool,
    recovered: Mutex<Option<patch::Recovered>>,
    recovery_done: AtomicBool,
    pub restart: AtomicBool,
}

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

/// `%APPDATA%/PowerAnalyzer` (BetterSPICE: `%APPDATA%/BetterSPICE`). PA_CONFIG_DIR replaces it (the update test, so
/// a test run never touches the owner's settings, crash note or window place).
pub fn config_dir() -> PathBuf {
    if let Some(d) = std::env::var_os("PA_CONFIG_DIR") {
        return PathBuf::from(d);
    }
    let base = std::env::var_os("APPDATA").or_else(|| std::env::var_os("XDG_CONFIG_HOME")).map(PathBuf::from).unwrap_or_else(|| {
        std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".config")).unwrap_or_default()
    });
    base.join("PowerAnalyzer")
}

fn exe() -> PathBuf {
    EXE.get().cloned().or_else(|| std::env::current_exe().ok()).unwrap_or_default()
}

fn platform() -> String {
    patch::platform_of(&exe())
}

fn root() -> PathBuf {
    patch::root_of(&exe())
}

fn webapp_dir() -> PathBuf {
    root().join(webapp::DIR)
}

fn trusted_keys() -> &'static str {
    sign::PUBLIC_KEY
}

fn downloads() -> PathBuf {
    config_dir().join("updates")
}

fn history_file() -> PathBuf {
    config_dir().join("update-history.json")
}

/// Note that this copy went from `from` to `to` through the app.
fn note_update(file: &Path, from: &str, to: &str) {
    if from == to {
        return;
    }
    let at = pa_update::schedule::now_secs();
    let body = json!({ "from": from, "to": to, "at": at }).to_string();
    if let Err(e) = std::fs::create_dir_all(file.parent().unwrap_or(Path::new("."))).and_then(|_| std::fs::write(file, body)) {
        eprintln!("PowerAnalyzer: cannot note the update ({e})");
    }
}

/// `poweranalyzer --version`, answered before any window (pa-patch reads the installed version this way).
pub fn version_cli(args: &[String]) -> bool {
    if args.get(1).map(String::as_str) == Some("--version") {
        println!("poweranalyzer {VERSION}");
        return true;
    }
    false
}

/// True in the unattended update test (PA_UPDATE_AUTOTEST=<file>): no window is shown, no single-instance hand-off.
pub fn autotest_on() -> bool {
    std::env::var_os("PA_UPDATE_AUTOTEST").is_some()
}

/// First thing in `run()`: remember the exe, and for a restart wait until the old process has gone.
pub fn at_start() {
    let _ = EXE.set(std::env::current_exe().unwrap_or_default());
    if let Some(pid) = std::env::var("PA_RESTART_WAIT_PID").ok().and_then(|s| s.parse::<u32>().ok()) {
        pa_update::wait_for_exit(pid);
        std::env::remove_var("PA_RESTART_WAIT_PID");
        RESTARTED.store(true, Ordering::SeqCst);
    }
}

/// Once per start, off the main thread: finish what the last patch left (patch::recover).
pub fn recover_at_start<R: Runtime>(app: &tauri::AppHandle<R>) {
    let rec = patch::recover(&root());
    if let Some(a) = &rec.finished {
        eprintln!("PowerAnalyzer: updated from {} to {} ({} files)", a.from, a.version, a.changed);
    }
    if let Some(v) = &rec.rolled_back {
        eprintln!("PowerAnalyzer: a patch to {v} was cut off and was put back");
    }
    if let Some(n) = &rec.not_put_back {
        eprintln!("PowerAnalyzer: a patch to {} was cut off; not put back yet: {}", n.version, n.files.join(", "));
    }
    let _ = std::fs::remove_dir_all(downloads());
    if let Some(st) = app.try_state::<UpdateState>() {
        *lock(&st.recovered) = Some(rec.clone());
        st.recovery_done.store(true, Ordering::SeqCst);
    }
    autotest(app, &rec);
}

fn local_webapp() -> Value {
    match webapp::read_checked(&webapp_dir()) {
        Ok((v, _)) => json!({ "version": v.version, "files": v.files.len() }),
        Err(e) if !webapp_dir().is_dir() => json!({ "missing": true, "error": e }),
        Err(e) => json!({ "error": e }),
    }
}

#[tauri::command]
pub async fn update_status<R: Runtime>(app: tauri::AppHandle<R>) -> Value {
    let st = app.state::<UpdateState>();
    for _ in 0..50 {
        if st.recovery_done.load(Ordering::SeqCst) {
            break;
        }
        tauri::async_runtime::spawn_blocking(|| std::thread::sleep(std::time::Duration::from_millis(100))).await.ok();
    }
    let rec = lock(&st.recovered).take();
    json!({
        "version": VERSION.to_string(),
        "platform": platform(),
        "root": root(),
        "server": !net::no_server(),
        "webapp": local_webapp(),
        "recovered": rec,
    })
}

#[tauri::command]
pub async fn update_check<R: Runtime>(app: tauri::AppHandle<R>, quiet: Option<bool>) -> Result<CheckResult, String> {
    let current = VERSION.to_string();
    let plat = platform();
    let file = config_dir().join("update-check.json");
    let quiet = quiet.unwrap_or(false);
    let r = tauri::async_runtime::spawn_blocking(move || {
        let now = pa_update::schedule::now_secs();
        let ask = || net::check(&current, &plat, trusted_keys());
        if quiet { pa_update::schedule::quiet(&file, &current, now, ask) } else { pa_update::schedule::forced(&file, &current, now, ask) }
    })
    .await
    .map_err(|e| e.to_string())?;
    *lock(&app.state::<UpdateState>().found) = r.update.clone();
    Ok(r)
}

#[tauri::command]
pub fn update_cancel<R: Runtime>(app: tauri::AppHandle<R>) {
    app.state::<UpdateState>().cancel.store(true, Ordering::Relaxed);
}

fn emit_progress<R: Runtime>(app: &tauri::AppHandle<R>, stage: &str, done: u64, total: u64) {
    let _ = app.emit("update://progress", json!({ "stage": stage, "done": done, "total": total }));
}

#[tauri::command]
pub async fn update_install<R: Runtime>(app: tauri::AppHandle<R>) -> Result<Value, String> {
    let found = lock(&app.state::<UpdateState>().found).clone();
    let update = found.ok_or("No update found. Check again.")?;
    app.state::<UpdateState>().cancel.store(false, Ordering::Relaxed);
    let h = app.clone();
    tauri::async_runtime::spawn_blocking(move || install_found(&h, &update)).await.map_err(|e| e.to_string())?
}

fn install_found<R: Runtime>(h: &tauri::AppHandle<R>, update: &Update) -> Result<Value, String> {
    let pkg = update.package.clone().ok_or("No package for this install.")?;
    let current = VERSION.to_string();
    let cancel_state = h.clone();
    let progress_h = h.clone();
    let file = net::download(&pkg, &downloads(), move |d, t| emit_progress(&progress_h, "download", d, t), move || cancel_state.state::<UpdateState>().cancel.load(Ordering::Relaxed))?;
    let bad = net::verified(&file, &pkg);
    if !bad.is_empty() {
        let _ = std::fs::remove_file(&file);
        return Err(format!("The download changed after its check ({}). It was deleted.", bad.join(", ")));
    }
    emit_progress(h, "install", 0, 0);
    match pkg.kind.as_str() {
        "patch" => {
            let p2 = h.clone();
            let mut on = move |d: u64, t: u64| emit_progress(&p2, "install", d, t);
            let a = patch::apply_on(&file, &root(), &platform(), &current, trusted_keys(), &mut on).map_err(String::from)?;
            let _ = std::fs::remove_file(&file);
            note_update(&history_file(), &current, &a.version);
            Ok(json!({ "restart": true, "version": a.version, "message": format!("Updated to {}. Restart to use it.", a.version) }))
        }
        "setup" => {
            std::process::Command::new(&file).spawn().map_err(|e| format!("The setup did not start ({e})."))?;
            Ok(json!({ "restart": false, "message": "Setup open. Finish it, then start PowerAnalyzer again." }))
        }
        k => Err(format!("Unknown package kind {k}.")),
    }
}

#[tauri::command]
pub fn update_restart<R: Runtime>(app: tauri::AppHandle<R>) {
    app.state::<UpdateState>().restart.store(true, Ordering::SeqCst);
    if let Some(w) = app.get_webview_window("main") {
        if let Err(e) = w.close() {
            eprintln!("PowerAnalyzer: restart: closing the window failed ({e})");
        }
    }
}

/// The main window has gone: start the new version when a restart was asked for.
pub fn on_main_destroyed<R: Runtime>(app: &tauri::AppHandle<R>) {
    let Some(st) = app.try_state::<UpdateState>() else { return };
    if !st.restart.swap(false, Ordering::SeqCst) {
        return;
    }
    let mut c = std::process::Command::new(exe());
    c.env("PA_RESTART_WAIT_PID", std::process::id().to_string());
    if let Err(e) = c.spawn() {
        eprintln!("PowerAnalyzer: the new version did not start ({e}): start it by hand");
    }
}

#[tauri::command]
pub fn unit_host() -> Option<String> {
    lock(&UNIT_HOST).clone()
}

#[tauri::command]
pub async fn webapp_unit(host: String) -> Result<Value, String> {
    tauri::async_runtime::spawn_blocking(move || unit::version(&host))
        .await
        .map_err(|e| e.to_string())?
        .map(|v| v.map(|v| json!({ "version": v.version, "files": v.files.len() })).unwrap_or(Value::Null))
}

#[tauri::command]
pub async fn webapp_push<R: Runtime>(app: tauri::AppHandle<R>, host: String) -> Result<Value, String> {
    app.state::<UpdateState>().cancel.store(false, Ordering::Relaxed);
    let h = app.clone();
    tauri::async_runtime::spawn_blocking(move || push_webapp(&h, &host)).await.map_err(|e| e.to_string())?
}

fn push_webapp<R: Runtime>(h: &tauri::AppHandle<R>, host: &str) -> Result<Value, String> {
    let e = h.clone();
    let mut on = move |stage: &str, file: &str, done: u64, total: u64| {
        let _ = e.emit("update://webapp", json!({ "stage": stage, "file": file, "done": done, "total": total }));
    };
    let c = h.clone();
    let cancel = move || c.state::<UpdateState>().cancel.load(Ordering::Relaxed);
    let v = unit::push(host, &webapp_dir(), &mut on, &cancel)?;
    Ok(json!({ "version": v.version, "files": v.files.len() }))
}

/// The unattended end-to-end test (PA_UPDATE_AUTOTEST=<file>, never set outside it), as BetterSPICE's: check,
/// download, install, start again, each step written to the file; the new version says who it is, puts its web app on
/// the unit named by PA_UPDATE_AUTOTEST_UNIT when set, and closes. No window is shown.
fn autotest<R: Runtime>(h: &tauri::AppHandle<R>, rec: &patch::Recovered) {
    let Some(path) = std::env::var_os("PA_UPDATE_AUTOTEST") else { return };
    let say = |text: String| {
        use std::io::Write;
        if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(&path) {
            let _ = writeln!(f, "{text}");
        }
    };
    let current = VERSION.to_string();
    say(format!("started {current} platform={} root={} finished={:?} rolled_back={:?} webapp={}", platform(), root().display(), rec.finished.as_ref().map(|a| a.version.clone()), rec.rolled_back, local_webapp()));
    if RESTARTED.load(Ordering::SeqCst) {
        say(format!("restarted as {current}"));
        if let Ok(host) = std::env::var("PA_UPDATE_AUTOTEST_UNIT") {
            match push_webapp(h, &host) {
                Ok(v) => say(format!("webapp pushed {v}")),
                Err(e) => say(format!("webapp push failed {e}")),
            }
        }
        h.exit(0);
        return;
    }
    let r = net::check(&current, &platform(), trusted_keys());
    say(format!("check ok={} latest={} webapp={} error={:?} update={:?}", r.ok, r.latest, r.webapp, r.error, r.update.as_ref().map(|u| (u.version.clone(), u.package.as_ref().map(|p| (p.asset.clone(), p.kind.clone(), p.size))))));
    let Some(u) = r.update else {
        h.exit(1);
        return;
    };
    match install_found(h, &u) {
        Ok(v) => {
            say(format!("installed {v}"));
            h.state::<UpdateState>().restart.store(true, Ordering::SeqCst);
            match h.get_webview_window("main") {
                Some(w) => {
                    let _ = w.close();
                }
                None => {
                    on_main_destroyed(h);
                    h.exit(0);
                }
            }
        }
        Err(e) => {
            say(format!("failed {e}"));
            h.exit(1);
        }
    }
}
