//! Desktop housekeeping, the BetterSPICE way (copied from BetterSPICE `src-tauri/src/desktop.rs`, 12-21):
//! the log file and panic hook, the unclean-exit note, the window's size and place (`window.json`), the close
//! question while a recording runs, file saving for exports, and `app_info` for the About box.
//! Everything lives in the settings folder `%APPDATA%/PowerAnalyzer` (update::config_dir).
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::collections::HashMap;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::{Mutex, MutexGuard};
use tauri::{Manager, Runtime};
use tauri_plugin_dialog::{DialogExt, MessageDialogButtons, MessageDialogKind, MessageDialogResult};

use crate::update::config_dir;

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

fn now() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

/* ------------------------------------------------------------ log */

pub fn log_path() -> PathBuf {
    config_dir().join("poweranalyzer.log")
}

/// One timestamped line on stderr and in the log; past 1 MiB the log starts over (the old one kept as .log.old).
pub fn log_line(msg: &str) {
    eprintln!("{msg}");
    if cfg!(test) {
        return; // the log is the user's
    }
    let p = log_path();
    if std::fs::metadata(&p).map(|m| m.len() > 1 << 20).unwrap_or(false) {
        let _ = std::fs::rename(&p, p.with_extension("log.old"));
    }
    let _ = std::fs::create_dir_all(config_dir());
    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(&p) {
        let _ = writeln!(f, "{} {msg}", now());
    }
}

static LAST_PANIC: Mutex<Option<String>> = Mutex::new(None);

/// Panics go to the log as well as to stderr (the release app has no console).
pub fn log_panics() {
    let default = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        let msg = info.payload().downcast_ref::<String>().map(|s| s.as_str()).or_else(|| info.payload().downcast_ref::<&str>().copied()).unwrap_or("no message");
        let text = match info.location() {
            Some(l) => format!("{msg} ({}:{})", l.file(), l.line()),
            None => msg.to_string(),
        };
        log_line(&format!("PowerAnalyzer panic on thread {}: {text}", std::thread::current().name().unwrap_or("?")));
        *lock(&LAST_PANIC) = Some(text);
        default(info);
    }));
}

/* ------------------------------------------------------------ unclean exit */

fn running_marker(dir: &Path) -> PathBuf {
    dir.join("running.pid")
}

/// The recording in progress, noted so a crash can offer the partial file.
fn recording_marker(dir: &Path) -> PathBuf {
    dir.join("recording.json")
}

/// Mark the run as started. True when the last run never reached `note_clean_exit_in` (crash, killed, power loss).
pub fn note_start_in(dir: &Path) -> bool {
    let p = running_marker(dir);
    let was = p.exists();
    if let Err(e) = std::fs::create_dir_all(dir).and_then(|_| std::fs::write(&p, std::process::id().to_string())) {
        log_line(&format!("PowerAnalyzer: cannot note the start ({e}). A crash will not be noticed at the next start"));
    }
    was
}

/// The run ends the normal way: the next start is not asked about a crash.
pub fn note_clean_exit_in(dir: &Path) {
    let _ = std::fs::remove_file(running_marker(dir));
    let _ = std::fs::remove_file(recording_marker(dir));
}

pub fn note_clean_exit() {
    note_clean_exit_in(&config_dir());
}

/// The crash state of the last run, found at this start (taken once by the page).
static CRASH: Mutex<Option<Value>> = Mutex::new(None);

/// What the last run left: unclean, and the recording it was writing when it still exists.
pub fn crash_state_in(dir: &Path, unclean: bool) -> Value {
    let rec = std::fs::read_to_string(recording_marker(dir)).ok().and_then(|t| serde_json::from_str::<Value>(&t).ok()).and_then(|v| v.get("path").and_then(Value::as_str).map(String::from));
    let rec = if unclean { rec.filter(|p| Path::new(p).is_file()) } else { None };
    let bytes = rec.as_ref().and_then(|p| std::fs::metadata(p).ok()).map(|m| m.len());
    json!({ "unclean": unclean, "recording": rec, "recordingBytes": bytes, "log": log_path() })
}

/// At the start of the window, before the recording marker of this run can exist.
pub fn note_start() {
    note_start_at(&config_dir());
}
/// Held as long as this run lives. A second start (the icon clicked again) hands over to the first: its notes are not touched.
static RUNNING: Mutex<Option<std::fs::File>> = Mutex::new(None);
fn claim(dir: &Path) -> bool {
    let _ = std::fs::create_dir_all(dir);
    let Ok(f) = std::fs::OpenOptions::new().create(true).write(true).truncate(false).open(dir.join("running.lock")) else { return true };
    if matches!(f.try_lock(), Err(std::fs::TryLockError::WouldBlock)) {
        return false;
    }
    *lock(&RUNNING) = Some(f);
    true
}
fn note_start_at(dir: &Path) {
    if !claim(dir) {
        return;
    }
    let unclean = note_start_in(dir);
    let state = crash_state_in(dir, unclean);
    if unclean {
        log_line(&format!("PowerAnalyzer: the last run did not close normally ({state})"));
    }
    let _ = std::fs::remove_file(recording_marker(dir));
    *lock(&CRASHED) = state["recording"].as_str().map(PathBuf::from);
    *lock(&CRASH) = Some(state);
}

/// `crash_state() -> {unclean: bool, recording: string|null, recordingBytes: number|null, log: string}`. Once per
/// start; later calls get `unclean: false`.
#[tauri::command]
pub fn crash_state() -> Value {
    lock(&CRASH).take().unwrap_or_else(|| json!({ "unclean": false, "recording": null, "recordingBytes": null, "log": log_path() }))
}

/// A recording's own name in the recordings folder, never a path.
fn rec_file(dir: &Path, file: &str) -> Result<PathBuf, String> {
    if !file.ends_with(".pacap") || file.contains(['/', '\\', ':']) || file.contains("..") {
        return Err("Bad file name.".into());
    }
    Ok(dir.join(file))
}

/// The file of a new recording. Names count whole seconds: one that is there already is never written over.
pub fn new_recording(dir: &Path, name: &str) -> std::io::Result<(std::fs::File, PathBuf)> {
    for k in 1.. {
        let p = dir.join(if k == 1 { format!("{name}.pacap") } else { format!("{name}-{k}.pacap") });
        match std::fs::OpenOptions::new().write(true).create_new(true).open(&p) {
            Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => {}
            r => return r.map(|f| (f, p)),
        }
    }
    unreachable!()
}

/// `rec_left({files}) -> [{file, bytes, at}]`: which of these recordings are in the recordings folder. `at` in ms.
#[tauri::command]
pub fn rec_left(files: Vec<String>) -> Vec<Value> {
    files.iter().filter_map(|f| {
        let m = std::fs::metadata(rec_file(&crate::rec_dir(), f).ok()?).ok().filter(|m| m.is_file())?;
        let at = m.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map(|d| d.as_millis() as u64).unwrap_or(0);
        Some(json!({ "file": f, "bytes": m.len(), "at": at }))
    }).collect()
}

fn read_part(p: &Path, from: u64, len: u64) -> std::io::Result<Vec<u8>> {
    use std::io::{Read, Seek, SeekFrom};
    let mut f = std::fs::File::open(p)?;
    f.seek(SeekFrom::Start(from))?;
    let mut b = Vec::new();
    f.take(len.min(16 << 20)).read_to_end(&mut b)?;
    Ok(b)
}
/// `rec_read({file, from, len}) -> bytes`: a piece of a recording in the recordings folder, at most 16 MiB.
#[tauri::command]
pub async fn rec_read(file: String, from: u64, len: u64) -> Result<tauri::ipc::Response, String> {
    let p = rec_file(&crate::rec_dir(), &file)?;
    let b = tauri::async_runtime::spawn_blocking(move || read_part(&p, from, len).map_err(|e| format!("{}: {e}", p.display()))).await.map_err(|e| e.to_string())??;
    Ok(tauri::ipc::Response::new(b))
}

/// Recordings the app was started with (a double click on a .pacap file), until the page takes them.
static GIVEN: Mutex<Vec<PathBuf>> = Mutex::new(Vec::new());
/// Those the page took: it reads these and no other file outside the recordings folder.
static TAKEN: Mutex<Vec<PathBuf>> = Mutex::new(Vec::new());

/// The recordings among the arguments of a start in folder `cwd`.
pub fn given_files(args: &[String], cwd: &Path) -> Vec<PathBuf> {
    args.iter().skip(1).map(|a| cwd.join(a)).filter(|p| p.extension().is_some_and(|e| e.eq_ignore_ascii_case("pacap")) && p.is_file()).collect()
}
/// Keeps them for the page. True when there are any.
pub fn give_files(args: &[String], cwd: &Path) -> bool {
    let f = given_files(args, cwd);
    let any = !f.is_empty();
    lock(&GIVEN).extend(f);
    any
}
/// `open_given() -> [{id, file, bytes}]`: the recordings the app was started with, each told once.
#[tauri::command]
pub fn open_given() -> Vec<Value> {
    let mut taken = lock(&TAKEN);
    std::mem::take(&mut *lock(&GIVEN)).into_iter().filter_map(|p| {
        let bytes = std::fs::metadata(&p).ok()?.len();
        let file = p.file_name()?.to_string_lossy().into_owned();
        taken.push(p);
        Some(json!({ "id": taken.len() - 1, "file": file, "bytes": bytes }))
    }).collect()
}
/// `given_read({id, from, len}) -> bytes`: a piece of one of them, at most 16 MiB.
#[tauri::command]
pub async fn given_read(id: usize, from: u64, len: u64) -> Result<tauri::ipc::Response, String> {
    let p = lock(&TAKEN).get(id).cloned().ok_or("No such file.")?;
    let b = tauri::async_runtime::spawn_blocking(move || read_part(&p, from, len).map_err(|e| format!("{}: {e}", p.display()))).await.map_err(|e| e.to_string())??;
    Ok(tauri::ipc::Response::new(b))
}

/// The one recording the page may delete: the file the crashed run was writing.
static CRASHED: Mutex<Option<PathBuf>> = Mutex::new(None);
fn delete_crashed(file: &str, dir: &Path, crashed: &Mutex<Option<PathBuf>>) -> Result<(), String> {
    let p = rec_file(dir, file)?;
    let mut c = lock(crashed);
    if c.as_deref() != Some(p.as_path()) {
        return Err("Only an unfinished recording can be deleted.".into());
    }
    std::fs::remove_file(&p).map_err(|e| format!("{}: {e}", p.display()))?;
    *c = None;
    Ok(())
}
/// `rec_delete({file})`: after the user's yes, the unfinished recording of the crashed run.
#[tauri::command]
pub fn rec_delete(file: String) -> Result<(), String> {
    delete_crashed(&file, &crate::rec_dir(), &CRASHED)
}

/// `record_start` / `record_stop` note the file in progress here.
pub fn note_recording(path: Option<&Path>) {
    let m = recording_marker(&config_dir());
    match path {
        Some(p) => {
            let _ = std::fs::write(&m, json!({ "path": p, "at": now() }).to_string());
        }
        None => {
            let _ = std::fs::remove_file(&m);
        }
    }
}

/* ------------------------------------------------------------ window state */

#[derive(Serialize, Deserialize, Default, Debug, Clone, Copy, PartialEq)]
pub struct WinState {
    pub x: i32,
    pub y: i32,
    pub w: u32,
    pub h: u32,
    pub maximized: bool,
}

fn win_path() -> PathBuf {
    config_dir().join("window.json")
}

/// Is the saved rectangle still (mostly) on one of the monitors? `monitors`: (x, y, w, h).
pub fn on_screen(s: &WinState, monitors: &[(i32, i32, u32, u32)]) -> bool {
    s.w >= 400
        && s.h >= 300
        && monitors.iter().any(|&(mx, my, mw, mh)| {
            // the title bar area (top 40 px, middle) must be visible
            let cx = s.x + s.w as i32 / 2;
            cx >= mx && cx < mx + mw as i32 && s.y >= my - 8 && s.y + 40 <= my + mh as i32
        })
}

const ISSUES: &str = "https://github.com/arwidcool/PowerAnalyzer/issues/new";
fn is_issue_url(url: &str) -> bool {
    url.strip_prefix(ISSUES).is_some_and(|r| r.is_empty() || r.starts_with('?')) && !url.chars().any(|c| c.is_control() || c.is_whitespace() || c == '"')
}
/// Open the issue page, and only that page, in the user's browser.
#[tauri::command]
pub fn open_issue(url: String) -> Result<(), String> {
    if !is_issue_url(&url) {
        return Err("not the issue page".into());
    }
    #[cfg(windows)]
    let mut c = std::process::Command::new("rundll32.exe");
    #[cfg(windows)]
    c.arg("url.dll,FileProtocolHandler");
    #[cfg(target_os = "macos")]
    let mut c = std::process::Command::new("open");
    #[cfg(all(unix, not(target_os = "macos")))]
    let mut c = std::process::Command::new("xdg-open");
    c.arg(&url).spawn().map(|_| ()).map_err(|e| e.to_string())
}
#[cfg(test)]
mod issue_tests {
    #[test]
    fn only_the_issue_page() {
        assert!(super::is_issue_url(super::ISSUES));
        assert!(super::is_issue_url(&format!("{}?title=a%20b&body=c", super::ISSUES)));
        for bad in ["https://example.com", "file:///c:/x.exe", "https://github.com/arwidcool/PowerAnalyzer/issues/newer", "https://github.com/arwidcool/PowerAnalyzer/issues/new?a=\" b"] {
            assert!(!super::is_issue_url(bad), "{bad}");
        }
    }
}

/// Build the main window hidden, put it where it was last time, then show it (it never appears centred and jumps).
/// The unattended update test never shows it.
pub fn create_main_window<R: Runtime>(app: &tauri::AppHandle<R>) -> Result<(), String> {
    let cfg = app.config().app.windows.iter().find(|w| w.label == "main").cloned().ok_or("no main window in tauri.conf.json")?;
    let w = tauri::WebviewWindowBuilder::from_config(app, &cfg).map_err(|e| e.to_string())?
        .visible(false)
        // The graph and the controls in windows of their own (ui state/popout.ts) open blank. Nothing else opens.
        .on_new_window(|url, _| if url.as_str() == "about:blank" { tauri::webview::NewWindowResponse::Allow } else { tauri::webview::NewWindowResponse::Deny })
        .build().map_err(|e| e.to_string())?;
    restore_window(&w);
    if !crate::update::autotest_on() {
        w.show().map_err(|e| e.to_string())?;
        let _ = w.set_focus();
    }
    Ok(())
}

/// What of the saved state is used: the rectangle, and maximized.
fn restored(s: &WinState, monitors: &[(i32, i32, u32, u32)]) -> (bool, bool) {
    let rect = on_screen(s, monitors);
    (rect, s.maximized) // maximized needs no place: it fills the screen the window is on
}

/// The app ends, by its window or by the system (a Windows shutdown destroys no window).
pub fn on_run_event<R: Runtime>(app: &tauri::AppHandle<R>, ev: &tauri::RunEvent) {
    if matches!(ev, tauri::RunEvent::Exit) {
        crate::stop_recording(app);
        note_clean_exit();
    }
}

fn restore_window<R: Runtime>(w: &tauri::WebviewWindow<R>) {
    let Some(s) = std::fs::read_to_string(win_path()).ok().and_then(|t| serde_json::from_str::<WinState>(&t).ok()) else { return };
    let mons: Vec<(i32, i32, u32, u32)> = w.available_monitors().unwrap_or_default().iter().map(|m| (m.position().x, m.position().y, m.size().width, m.size().height)).collect();
    // monitor unplugged or resolution changed: keep the centred default
    let (rect, max) = restored(&s, &mons);
    let placed = if rect { w.set_size(tauri::PhysicalSize::new(s.w, s.h)).and_then(|_| w.set_position(tauri::PhysicalPosition::new(s.x, s.y))) } else { Ok(()) }
        .and_then(|_| if max { w.maximize() } else { Ok(()) });
    if let Err(e) = placed {
        log_line(&format!("PowerAnalyzer: cannot restore the window size and place ({e}). Using the default"));
    }
}

fn save_window<R: Runtime>(w: &tauri::Window<R>) {
    if crate::update::autotest_on() {
        return;
    }
    let maximized = w.is_maximized().unwrap_or(false);
    let minimized = w.is_minimized().unwrap_or(false);
    let mut s: WinState = std::fs::read_to_string(win_path()).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default();
    // Windows reports a minimized window as not maximized: keep the stored state while minimized
    if !minimized {
        s.maximized = maximized;
    }
    if !maximized && !minimized {
        if let (Ok(p), Ok(z)) = (w.outer_position(), w.inner_size()) {
            s = WinState { x: p.x, y: p.y, w: z.width, h: z.height, maximized: false };
        }
    }
    let r = std::fs::create_dir_all(config_dir()).and_then(|_| std::fs::write(win_path(), serde_json::to_string(&s).unwrap_or_default()));
    if let Err(e) = r {
        log_line(&format!("PowerAnalyzer: cannot save the window place to {}: {e}", win_path().display()));
    }
}

/* ------------------------------------------------------------ close */

/// Set once the user confirmed: the next close goes through.
static CLOSING: AtomicBool = AtomicBool::new(false);
/// The question is on screen: a second click must not stack another.
static ASKING: AtomicBool = AtomicBool::new(false);

/// Window event hook: remembers the window rectangle, asks before closing while a recording runs.
pub fn on_window_event<R: Runtime>(w: &tauri::Window<R>, ev: &tauri::WindowEvent) {
    if w.label() != "main" {
        return;
    }
    if let tauri::WindowEvent::Destroyed = ev {
        note_clean_exit();
        crate::update::on_main_destroyed(&w.app_handle().clone());
        return;
    }
    let tauri::WindowEvent::CloseRequested { api, .. } = ev else { return };
    save_window(w);
    let app = w.app_handle().clone();
    if CLOSING.load(Ordering::SeqCst) || !crate::recording_running(&app) {
        crate::stop_recording(&app);
        return;
    }
    api.prevent_close();
    if ASKING.swap(true, Ordering::SeqCst) {
        return;
    }
    std::thread::spawn(move || {
        let r = app
            .dialog()
            .message("A recording is running. Stop it and close?")
            .title("Recording")
            .kind(MessageDialogKind::Warning)
            .buttons(MessageDialogButtons::OkCancelCustom("Stop and close".into(), "Cancel".into()))
            .blocking_show_with_result();
        ASKING.store(false, Ordering::SeqCst);
        let yes = matches!(r, MessageDialogResult::Ok) || matches!(r, MessageDialogResult::Custom(ref s) if s == "Stop and close");
        if yes {
            crate::stop_recording(&app);
            CLOSING.store(true, Ordering::SeqCst);
            if let Some(w) = app.get_webview_window("main") {
                if let Err(e) = w.close() {
                    log_line(&format!("PowerAnalyzer: closing the window failed ({e})"));
                    let _ = w.destroy();
                }
            }
        } else {
            // Cancel: an update's restart stays off until it is asked for again
            app.state::<crate::update::UpdateState>().restart.store(false, Ordering::SeqCst);
        }
    });
}

/* ------------------------------------------------------------ files for exports */

#[derive(Deserialize, Clone, Debug)]
pub struct Filter {
    pub name: String,
    pub extensions: Vec<String>,
}

pub(crate) fn decode_base64(s: &str) -> Result<Vec<u8>, String> {
    let s = s.split_once(',').map(|(h, b)| if h.contains("base64") { b } else { s }).unwrap_or(s);
    let val = |c: u8| -> Option<u32> {
        Some(match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' | b'-' => 62,
            b'/' | b'_' => 63,
            _ => return None,
        } as u32)
    };
    let mut out = Vec::with_capacity(s.len() * 3 / 4);
    let (mut acc, mut bits) = (0u32, 0u32);
    for &c in s.as_bytes() {
        if c == b'=' || c.is_ascii_whitespace() {
            continue;
        }
        let v = val(c).ok_or("The data is not base64.")?;
        acc = (acc << 6) | v;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((acc >> bits) as u8);
            acc &= (1 << bits) - 1;
        }
    }
    Ok(out)
}

/// The save dialog. None: the user cancelled.
fn pick_save<R: Runtime>(app: &tauri::AppHandle<R>, title: Option<String>, suggested_name: Option<String>, filters: Option<Vec<Filter>>) -> Result<Option<PathBuf>, String> {
    let mut d = app.dialog().file().set_title(title.unwrap_or_else(|| "Save file".into()));
    if let Some(n) = suggested_name {
        d = d.set_file_name(n);
    }
    for f in filters.unwrap_or_default() {
        let ext: Vec<&str> = f.extensions.iter().map(|s| s.as_str()).collect();
        d = d.add_filter(f.name, &ext);
    }
    let Some(fp) = d.blocking_save_file() else { return Ok(None) };
    fp.into_path().map(Some).map_err(|e| format!("Not a local path ({e}). Save to a local drive."))
}

/// `save_bytes({base64, suggestedName?, filters?: [{name, extensions}], title?}) -> string | null`: asks where,
/// writes the bytes, returns the path; null when cancelled.
#[tauri::command]
pub async fn save_bytes<R: Runtime>(app: tauri::AppHandle<R>, base64: String, suggested_name: Option<String>, filters: Option<Vec<Filter>>, title: Option<String>) -> Result<Option<String>, String> {
    let bytes = decode_base64(&base64)?;
    tauri::async_runtime::spawn_blocking(move || -> Result<Option<String>, String> {
        let Some(p) = pick_save(&app, title, suggested_name, filters)? else { return Ok(None) };
        std::fs::write(&p, &bytes).map_err(|e| format!("{}: {e}", p.display()))?;
        Ok(Some(p.display().to_string()))
    })
    .await
    .map_err(|e| e.to_string())?
}

static CSV_ID: AtomicU32 = AtomicU32::new(1);
/// Open CSV files by id: the writer and its path.
type CsvFiles = HashMap<u32, (std::io::BufWriter<std::fs::File>, PathBuf)>;
static CSV: Mutex<Option<CsvFiles>> = Mutex::new(None);

/// `csv_begin({suggestedName?, title?, header}) -> {id, path} | null`: asks where, creates the file, writes `header`
/// (the first line or lines, as given). null when cancelled.
#[tauri::command]
pub async fn csv_begin<R: Runtime>(app: tauri::AppHandle<R>, suggested_name: Option<String>, title: Option<String>, header: String) -> Result<Option<Value>, String> {
    tauri::async_runtime::spawn_blocking(move || -> Result<Option<Value>, String> {
        let filters = Some(vec![Filter { name: "CSV".into(), extensions: vec!["csv".into()] }]);
        let Some(p) = pick_save(&app, title, suggested_name, filters)? else { return Ok(None) };
        let f = std::fs::File::create(&p).map_err(|e| format!("{}: {e}", p.display()))?;
        let mut w = std::io::BufWriter::with_capacity(1 << 20, f);
        w.write_all(header.as_bytes()).map_err(|e| format!("{}: {e}", p.display()))?;
        let id = CSV_ID.fetch_add(1, Ordering::SeqCst);
        lock(&CSV).get_or_insert_with(HashMap::new).insert(id, (w, p.clone()));
        Ok(Some(json!({ "id": id, "path": p })))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// `csv_append({id, text}) -> null`: one piece of rows, written as given.
#[tauri::command]
pub fn csv_append(id: u32, text: String) -> Result<(), String> {
    let mut g = lock(&CSV);
    let (w, p) = g.as_mut().and_then(|m| m.get_mut(&id)).ok_or("No such CSV file.")?;
    w.write_all(text.as_bytes()).map_err(|e| format!("{}: {e}", p.display()))
}

/// `csv_end({id}) -> string`: flush and close, returns the path. Also the way to give up: the file stays as written.
#[tauri::command]
pub fn csv_end(id: u32) -> Result<String, String> {
    let (mut w, p) = lock(&CSV).as_mut().and_then(|m| m.remove(&id)).ok_or("No such CSV file.")?;
    w.flush().map_err(|e| format!("{}: {e}", p.display()))?;
    Ok(p.display().to_string())
}

/* ------------------------------------------------------------ About */

/// `app_info() -> {app, version, engine, webview, tauri, os, configDir, logFile, recordings, unit}` for the About box.
#[tauri::command]
pub fn app_info() -> Value {
    // poweranalyzer.py and pa.cmd lie beside the exe (scripts/package.mjs)
    let clients = std::env::current_exe().ok().and_then(|e| Some(e.parent()?.join("clients"))).filter(|d| d.is_dir());
    json!({
        "app": "PowerAnalyzer",
        "version": crate::update::VERSION,
        "engine": env!("CARGO_PKG_VERSION"),
        "webview": tauri::webview_version().unwrap_or_else(|e| format!("unknown ({e})")),
        "tauri": tauri::VERSION,
        "os": format!("{} {}", std::env::consts::OS, std::env::consts::ARCH),
        "configDir": config_dir(),
        "logFile": log_path(),
        "recordings": crate::rec_dir(),
        "clients": clients,
        "exe": std::env::current_exe().ok(),
        "unit": crate::update::unit_host(),
    })
}

#[cfg(test)]
#[allow(clippy::unwrap_used)]
mod tests {
    use super::*;

    #[test]
    fn a_window_off_every_monitor_keeps_the_default() {
        let mons = [(0, 0, 1920, 1080)];
        assert!(on_screen(&WinState { x: 100, y: 100, w: 1600, h: 900, maximized: false }, &mons));
        assert!(!on_screen(&WinState { x: 3000, y: 100, w: 1600, h: 900, maximized: false }, &mons), "on a monitor that is gone");
        assert!(!on_screen(&WinState { x: 100, y: 1060, w: 1600, h: 900, maximized: false }, &mons), "title bar below the screen");
        assert!(!on_screen(&WinState { x: 100, y: 100, w: 200, h: 900, maximized: false }, &mons), "too small");
        assert!(on_screen(&WinState { x: 2000, y: 0, w: 1600, h: 900, maximized: false }, &[(0, 0, 1920, 1080), (1920, 0, 2560, 1440)]));
    }

    #[test]
    fn an_unclean_exit_is_noticed_once_and_names_the_recording() {
        let d = std::env::temp_dir().join(format!("pa-crash-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        assert!(!note_start_in(&d), "first start");
        let rec = d.join("x.pacap");
        std::fs::write(&rec, b"PAS1").unwrap();
        std::fs::write(recording_marker(&d), json!({ "path": rec }).to_string()).unwrap();
        assert!(note_start_in(&d), "no clean exit before");
        let s = crash_state_in(&d, true);
        assert_eq!(s["recording"].as_str().map(PathBuf::from), Some(rec.clone()));
        assert_eq!(s["recordingBytes"], 4);
        note_clean_exit_in(&d);
        assert!(!note_start_in(&d), "clean exit");
        assert!(crash_state_in(&d, false)["recording"].is_null());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn recordings_are_read_in_pieces_and_only_the_crashed_one_is_deleted() {
        let d = std::env::temp_dir().join(format!("pa-left-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        for bad in ["../x.pacap", "a/b.pacap", "a\\b.pacap", "C:x.pacap", "x.txt", "..pacap"] {
            assert!(rec_file(&d, bad).is_err(), "{bad}");
        }
        for n in ["a.pacap", "b.pacap"] {
            std::fs::write(d.join(n), b"0123456789").unwrap();
        }
        assert_eq!(read_part(&d.join("a.pacap"), 3, 4).unwrap(), b"3456");
        assert_eq!(read_part(&d.join("a.pacap"), 8, 99).unwrap(), b"89");
        let c = Mutex::new(Some(d.join("a.pacap")));
        assert!(delete_crashed("b.pacap", &d, &c).is_err());
        assert!(d.join("b.pacap").exists());
        delete_crashed("a.pacap", &d, &c).unwrap();
        assert!(!d.join("a.pacap").exists());
        assert!(delete_crashed("a.pacap", &d, &c).is_err(), "once");
        std::fs::remove_file(d.join("b.pacap")).unwrap();
        std::fs::remove_dir(&d).unwrap();
    }

    #[test]
    fn a_second_start_leaves_the_notes_of_the_running_one() {
        let d = std::env::temp_dir().join(format!("pa-second-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        note_start_at(&d); // the window the user works in
        std::fs::write(recording_marker(&d), b"{}").unwrap(); // it records
        note_start_at(&d); // the icon clicked again: this one hands over to the first and ends
        assert!(recording_marker(&d).exists(), "the recording is no longer known after a crash");
        note_clean_exit_in(&d);
        assert!(!running_marker(&d).exists());
        *lock(&RUNNING) = None;
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn maximized_at_the_first_run_is_kept() {
        let mons = [(0, 0, 1920, 1080)];
        assert_eq!(restored(&WinState { maximized: true, ..Default::default() }, &mons), (false, true), "never had a size of its own");
        assert_eq!(restored(&WinState { x: 100, y: 100, w: 1600, h: 900, maximized: true }, &mons), (true, true));
        assert_eq!(restored(&WinState { x: 3000, y: 100, w: 1600, h: 900, maximized: true }, &mons), (false, true), "its monitor is gone");
        assert_eq!(restored(&WinState::default(), &mons), (false, false));
    }

    #[test]
    fn the_end_by_the_system_is_a_clean_one() {
        let d = std::env::temp_dir().join(format!("pa-exit-{}", std::process::id()));
        std::env::set_var("PA_CONFIG_DIR", &d); // no other test reads it
        assert!(!note_start_in(&d));
        let app = tauri::test::mock_app();
        on_run_event(app.handle(), &tauri::RunEvent::Exit);
        assert!(!running_marker(&d).exists(), "the next start would ask about a crash");
        std::env::remove_var("PA_CONFIG_DIR");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_double_clicked_recording_reaches_the_page_once() {
        let d = std::env::temp_dir().join(format!("pa-given-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        std::fs::write(d.join("my rec.PACAP"), b"0123456789").unwrap();
        std::fs::write(d.join("note.txt"), b"x").unwrap();
        let args = |a: &[&str]| std::iter::once("poweranalyzer.exe").chain(a.iter().copied()).map(String::from).collect::<Vec<_>>();
        let whole = d.join("my rec.PACAP").display().to_string();
        for (a, n) in [(vec![whole.as_str()], 1), (vec!["my rec.PACAP"], 1), (vec!["note.txt", "gone.pacap", "--flag"], 0), (vec![], 0)] {
            assert_eq!(given_files(&args(&a), &d).len(), n, "{a:?}");
        }
        assert!(give_files(&args(&[&whole]), Path::new("C:/")));
        let got = open_given();
        assert_eq!((got.len(), got[0]["file"].as_str(), got[0]["bytes"].as_u64()), (1, Some("my rec.PACAP"), Some(10)));
        assert!(open_given().is_empty());
        let id = got[0]["id"].as_u64().unwrap() as usize;
        assert!(tauri::async_runtime::block_on(given_read(id, 2, 3)).is_ok());
        assert!(tauri::async_runtime::block_on(given_read(id + 1, 0, 3)).is_err());
        std::fs::remove_file(d.join("my rec.PACAP")).unwrap();
        std::fs::remove_file(d.join("note.txt")).unwrap();
        let _ = std::fs::remove_dir(&d);
    }

    #[test]
    fn a_new_recording_never_takes_the_file_of_another() {
        let d = std::env::temp_dir().join(format!("pa-new-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        std::fs::write(d.join("capture-1.pacap"), b"first").unwrap();
        let (mut f, p) = new_recording(&d, "capture-1").unwrap();
        f.write_all(b"second").unwrap();
        drop(f);
        assert_eq!(std::fs::read(d.join("capture-1.pacap")).unwrap(), b"first");
        assert_eq!(std::fs::read(&p).unwrap(), b"second");
        assert!(rec_file(&d, p.file_name().unwrap().to_str().unwrap()).is_ok());
        std::fs::remove_file(d.join("capture-1.pacap")).unwrap();
        std::fs::remove_file(p).unwrap();
        std::fs::remove_dir(&d).unwrap();
    }

    #[test]
    fn base64_reads_back() {
        assert_eq!(decode_base64("aGVsbG8=").unwrap(), b"hello");
        assert_eq!(decode_base64("data:image/png;base64,AAEC").unwrap(), vec![0, 1, 2]);
        assert!(decode_base64("a*b").is_err());
    }
}
