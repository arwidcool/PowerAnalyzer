//! PowerAnalyzer desktop shell. Thin on purpose (BetterSPICE pattern): the link lives in pa-link, the engine in
//! pa-dsp / pa-wasm, the UI in ui/. Commands are one-line wrappers; stream bytes go to the page over the `palive`
//! scheme, one pull per screen frame.
//!
//! Owner rules: the app never turns the output on by itself, and never sends a command the user did not ask for.

mod agent;
mod desktop;
mod discover;
mod gaps;
mod rechead;
mod update;

use pa_link::{Console, Scpi, Stream};
use std::fs::File;
use std::io::{BufWriter, Write};
use std::path::PathBuf;
use std::sync::{Mutex, MutexGuard};
use tauri::http::Response;

#[derive(Default)]
struct Unit {
    scpi: Mutex<Option<Scpi>>,
    stream: Mutex<Option<Stream>>,
    /// The text console, open while the Console tab uses it.
    console: Mutex<Option<Console>>,
    /// The recording: raw stream bytes go to it the moment they are pulled, exactly as the unit sent them.
    /// `rows`: a recording of means, made and handed over by the page.
    rec: Mutex<Option<Rec>>,
}

struct Rec {
    w: BufWriter<File>,
    path: PathBuf,
    rows: bool,
}

/// Recordings folder: Documents\PowerAnalyzer.
pub(crate) fn rec_dir() -> PathBuf {
    let home = std::env::var_os("USERPROFILE").or_else(|| std::env::var_os("HOME")).map(PathBuf::from).unwrap_or_default();
    home.join("Documents").join("PowerAnalyzer")
}

/// Start a recording: `<name>.pacap` in the recordings folder, the header first. Returns the full path.
#[tauri::command]
fn record_start(name: String, header: Vec<u8>, rows: bool, unit: tauri::State<'_, Unit>) -> Result<String, String> {
    if name.is_empty() || name.contains(['/', '\\', ':', '.']) {
        return Err("Bad file name.".into());
    }
    let dir = rec_dir();
    std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
    let (f, path) = desktop::new_recording(&dir, &name).map_err(|e| e.to_string())?;
    let mut w = BufWriter::with_capacity(1 << 20, f);
    w.write_all(&header).map_err(|e| e.to_string())?;
    *lock(&unit.rec) = Some(Rec { w, path: path.clone(), rows });
    desktop::note_recording(Some(&path));
    Ok(path.display().to_string())
}

/// Rows of a recording of means, as the page made them (raw body).
#[tauri::command]
fn record_rows(request: tauri::ipc::Request<'_>, unit: tauri::State<'_, Unit>) -> Result<(), String> {
    let tauri::ipc::InvokeBody::Raw(b) = request.body() else { return Err("No rows.".into()) };
    match lock(&unit.rec).as_mut() {
        Some(r) if r.rows => {
            r.w.write_all(b).map_err(|e| e.to_string())?;
            // a second of rows at most stays behind when the app is killed
            r.w.flush().map_err(|e| e.to_string())
        }
        _ => Err("Not recording.".into()),
    }
}

/// Stop the recording and close the file. `header`: the header lines again, as long as at the start, now with the marks
/// and the time of the first sample. Returns its path.
#[tauri::command]
fn record_stop(header: Option<Vec<u8>>, unit: tauri::State<'_, Unit>) -> Result<String, String> {
    match lock(&unit.rec).take() {
        Some(Rec { mut w, path: p, .. }) => {
            desktop::note_recording(None);
            w.flush().map_err(|e| e.to_string())?;
            drop(w);
            if let Some(h) = header {
                rechead::rewrite(&p, &h).map_err(|e| format!("{} is saved without its marks: {e}", p.display()))?;
            }
            Ok(p.display().to_string())
        }
        None => Err("Not recording.".into()),
    }
}

/// Save one trigger capture as its own file in the recordings folder. Never overwrites. Returns its path.
#[tauri::command]
async fn capture_save(name: String, base64: String) -> Result<String, String> {
    if name.is_empty() || name.contains(['/', '\\', ':', '.']) {
        return Err("Bad file name.".into());
    }
    let bytes = desktop::decode_base64(&base64)?;
    let dir = rec_dir();
    std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
    let path = dir.join(format!("{name}.pacap"));
    let mut f = File::create_new(&path).map_err(|e| e.to_string())?;
    f.write_all(&bytes).map_err(|e| e.to_string())?;
    Ok(path.display().to_string())
}

/// True while a recording is being written (the close question).
pub(crate) fn recording_running<R: tauri::Runtime>(app: &tauri::AppHandle<R>) -> bool {
    use tauri::Manager;
    let Some(u) = app.try_state::<Unit>() else { return false };
    let running = lock(&u.rec).is_some();
    running
}

/// Stop the recording at close: flush and close the file. A failed flush is logged, never dropped silently.
pub(crate) fn stop_recording<R: tauri::Runtime>(app: &tauri::AppHandle<R>) {
    use tauri::Manager;
    let Some(u) = app.try_state::<Unit>() else { return };
    let taken = lock(&u.rec).take();
    if let Some(Rec { mut w, path: p, .. }) = taken {
        desktop::note_recording(None);
        if let Err(e) = w.flush() {
            desktop::log_line(&format!("PowerAnalyzer: the recording {} could not be finished at close ({e})", p.display()));
        }
    }
}

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|p| p.into_inner())
}

/// Open SCPI and the stream to a unit (host name or address). Sends nothing to the unit.
#[tauri::command(async)]
fn connect(host: String, unit: tauri::State<'_, Unit>) -> Result<(), String> {
    let s = Scpi::open(&host).map_err(|e| e.to_string())?;
    let st = Stream::open(&host).map_err(|e| e.to_string())?;
    *lock(&unit.scpi) = Some(s);
    *lock(&unit.stream) = Some(st);
    *lock(&unit.console) = None;
    *lock(&update::UNIT_HOST) = Some(host);
    Ok(())
}

#[tauri::command]
fn disconnect(unit: tauri::State<'_, Unit>) {
    *lock(&unit.stream) = None;
    *lock(&unit.scpi) = None;
    *lock(&unit.console) = None;
    *lock(&update::UNIT_HOST) = None;
}

/// One SCPI line, sent only when the user asked for it.
#[tauri::command(async)]
fn scpi(line: String, unit: tauri::State<'_, Unit>) -> Result<String, String> {
    match lock(&unit.scpi).as_mut() {
        Some(s) => s.send(&line).map_err(|e| e.to_string()),
        None => Err("Not connected.".into()),
    }
}

/// One line to the unit's text console, sent only when the user typed it. Opens the console on first use.
#[tauri::command(async)]
fn console_send(line: String, unit: tauri::State<'_, Unit>) -> Result<(), String> {
    let host = lock(&update::UNIT_HOST).clone().ok_or("Not connected.")?;
    let mut c = lock(&unit.console);
    if c.is_none() {
        *c = Some(Console::open(&host).map_err(|e| e.to_string())?);
    }
    let Some(k) = c.as_mut() else { return Err("Not connected.".into()) };
    k.send(&line).map_err(|e| {
        *c = None;
        e.to_string()
    })
}

/// The console text that arrived since the last call.
#[tauri::command]
fn console_pull(unit: tauri::State<'_, Unit>) -> String {
    lock(&unit.console).as_ref().map(|c| c.pull()).unwrap_or_default()
}

#[tauri::command]
fn app_version() -> &'static str {
    update::VERSION
}

pub fn run() {
    let args: Vec<String> = std::env::args().collect();
    if update::version_cli(&args) || pa_mcp::cli(&args, update::VERSION) {
        return;
    }
    if let Some(code) = pa_test::cli(&args) {
        std::process::exit(code);
    }
    desktop::log_panics();
    update::at_start();
    let mut b = tauri::Builder::default();
    // the unattended update test runs beside the owner's window: no hand-off to it
    if !update::autotest_on() {
        b = b.plugin(tauri_plugin_single_instance::init(|app, args, cwd| {
            use tauri::{Emitter, Manager};
            if desktop::give_files(&args, std::path::Path::new(&cwd)) {
                let _ = app.emit("given", ());
            }
            if let Some(w) = app.get_webview_window("main") {
                let _ = w.unminimize();
                let _ = w.set_focus();
            }
        }));
    }
    desktop::note_start();
    desktop::give_files(&args, &std::env::current_dir().unwrap_or_default());
    b.plugin(tauri_plugin_dialog::init())
        .manage(Unit::default())
        .manage(agent::AgentPort::default())
        .manage(update::UpdateState::default())
        .setup(|app| {
            let h = app.handle().clone();
            if let Err(e) = desktop::create_main_window(&h) {
                desktop::log_line(&format!("PowerAnalyzer: the window could not be made ({e})"));
                return Err(e.into());
            }
            let h2 = h.clone();
            let _ = std::thread::Builder::new().name("pa-update-recover".into()).spawn(move || update::recover_at_start(&h2));
            Ok(())
        })
        .on_window_event(desktop::on_window_event)
        .register_uri_scheme_protocol("palive", |ctx, req| {
            use tauri::Manager;
            let unit = ctx.app_handle().state::<Unit>();
            let body = match req.uri().path() {
                "/pull" => lock(&unit.stream).as_ref().map(|s| s.pull()).unwrap_or_default(),
                _ => Vec::new(),
            };
            // Bytes go to the recording before the page sees them; the page marks a chunk as recorded by X-Rec.
            let mut recorded = "0";
            if let Some(r) = lock(&unit.rec).as_mut() {
                if !body.is_empty() && !r.rows {
                    recorded = if r.w.write_all(&body).is_ok() { "1" } else { "fail" };
                }
            }
            Response::builder()
                .header("Content-Type", "application/octet-stream")
                .header("X-Rec", recorded)
                .header("Access-Control-Expose-Headers", "X-Rec")
                .header("Access-Control-Allow-Origin", "*")
                .body(body)
                .unwrap_or_else(|_| Response::new(Vec::new()))
        })
        .invoke_handler(tauri::generate_handler![
            connect,
            disconnect,
            scpi,
            app_version,
            record_start,
            record_rows,
            record_stop,
            update::update_status,
            update::update_check,
            update::update_install,
            update::update_cancel,
            update::update_restart,
            update::unit_host,
            update::webapp_unit,
            update::webapp_push,
            console_send,
            console_pull,
            agent::agent_port,
            agent::agent_reply,
            agent::agent_drop,
            discover::scan_units,
            gaps::disk_free,
            gaps::fw_call,
            gaps::fw_put,
            gaps::fw_usb,
            gaps::fw_usb_update,
            gaps::card_files,
            gaps::card_get,
            gaps::card_put,
            capture_save,
            desktop::crash_state,
            desktop::rec_left,
            desktop::rec_read,
            desktop::rec_delete,
            desktop::open_given,
            desktop::given_read,
            desktop::save_bytes,
            desktop::csv_begin,
            desktop::csv_append,
            desktop::csv_end,
            desktop::app_info,
            desktop::open_issue,
        ])
        .build(tauri::generate_context!())
        .map(|app| app.run(|h, ev| desktop::on_run_event(h, &ev)))
        .unwrap_or_else(|e| desktop::log_line(&format!("PowerAnalyzer failed to start: {e}")));
}
