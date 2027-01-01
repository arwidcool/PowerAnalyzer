//! The web app upload to a unit's SD card over HTTP (docs/DEVICE-WEB.md, "Updating the web app on the card"):
//! `POST /api/update/begin` with the new PA.VER, `PUT /api/update/file/<NAME>` per file, `POST /api/update/commit`,
//! `POST /api/update/abort` on any failure after begin. The unit checks every file against the staged PA.VER, swaps
//! them in and writes PA.VER last; a commit cut by a power loss is finished at the next boot.
//! Every answer is checked here too: the size and sha256 the unit read back must be the file's.
use crate::webapp::{self, PaVer};
use serde_json::Value;
use std::path::Path;
use std::time::Duration;

pub(crate) fn agent() -> ureq::Agent {
    ureq::Agent::config_builder()
        .proxy(None)
        .http_status_as_error(false)
        .max_redirects(0)
        .timeout_connect(Some(Duration::from_secs(5)))
        .timeout_recv_response(Some(Duration::from_secs(60)))
        .timeout_recv_body(Some(Duration::from_secs(60)))
        .build()
        .new_agent()
}

/// `host` or `host:port` as typed (no scheme, no path).
pub(crate) fn base(host: &str) -> Result<String, String> {
    let h = host.trim().trim_start_matches("http://").trim_end_matches('/');
    if h.is_empty() || h.contains(['/', '?', '#', '@', ' ']) {
        return Err(format!("{host} is not a unit address"));
    }
    Ok(format!("http://{h}"))
}

pub(crate) fn answer(mut r: ureq::http::Response<ureq::Body>, what: &str) -> Result<Value, String> {
    let st = r.status().as_u16();
    let body = r.body_mut().with_config().limit(64 * 1024).read_to_vec().map_err(|e| format!("{what}: {e}"))?;
    let v: Value = serde_json::from_slice(&body).unwrap_or(Value::Null);
    if st != 200 || v.get("ok").and_then(Value::as_bool) != Some(true) {
        return Err(match (st, v.get("error").and_then(Value::as_str)) {
            (409, Some("another client drives the unit")) => "Another page drives the unit. Close it, then try again.".into(),
            (409, Some(e)) => format!("{what}: {e}."), // busy, in the unit's own words
            (_, e) => format!("{what}: HTTP {st}, {}", e.unwrap_or("no answer")),
        });
    }
    Ok(v)
}

/// The unit's web app version file, None when the card has none (404).
pub fn version(host: &str) -> Result<Option<PaVer>, String> {
    let url = format!("{}/{}", base(host)?, webapp::VERSION_FILE);
    let mut r = agent().get(&url).call().map_err(|e| format!("Unit not reachable ({e})."))?;
    match r.status().as_u16() {
        404 => Ok(None),
        200 => {
            let b = r.body_mut().with_config().limit(256 * 1024).read_to_vec().map_err(|e| e.to_string())?;
            webapp::parse(&b).map(Some)
        }
        s => Err(format!("PA.VER: HTTP {s}")),
    }
}

/// Stage, `file` or `commit`, the file name, bytes sent of the file, its size.
pub type Progress<'a> = &'a mut dyn FnMut(&str, &str, u64, u64);

/// Put the web app in `dir` (checked against its PA.VER first) on the unit's card. Returns the version the unit
/// reads back after the commit. Any failure after `begin` aborts the update on the unit, so the old web app stays.
pub fn push(host: &str, dir: &Path, progress: Progress, cancel: &dyn Fn() -> bool) -> Result<PaVer, String> {
    let (ver, ver_bytes) = webapp::read_checked(dir)?;
    let b = base(host)?;
    let a = agent();
    let begin = a.post(&format!("{b}/api/update/begin")).header("Content-Type", "application/json").send(&ver_bytes[..]).map_err(|e| format!("Unit not reachable ({e})."))?;
    answer(begin, "begin")?;
    let mut run = || -> Result<(), String> {
        for f in &ver.files {
            if cancel() {
                return Err("Cancelled.".into());
            }
            progress("file", &f.file, 0, f.bytes);
            let bytes = std::fs::read(dir.join(&f.file)).map_err(|e| format!("{}: {e}", f.file))?;
            let r = a.put(&format!("{b}/api/update/file/{}", f.file)).header("Content-Type", "application/octet-stream").send(&bytes[..]).map_err(|e| format!("{}: {e}", f.file))?;
            let v = answer(r, &f.file)?;
            let sha = v.get("sha256").and_then(Value::as_str).unwrap_or("");
            let size = v.get("size").and_then(Value::as_u64).unwrap_or(u64::MAX);
            if !sha.eq_ignore_ascii_case(&f.sha256) || size != f.bytes {
                return Err(format!("{}: the unit wrote {size} bytes, sha256 {sha}, not the file", f.file));
            }
            progress("file", &f.file, f.bytes, f.bytes);
        }
        progress("commit", "", 0, 0);
        let r = a.post(&format!("{b}/api/update/commit")).send_empty().map_err(|e| format!("commit: {e}"))?;
        answer(r, "commit").map(|_| ())
    };
    if let Err(e) = run() {
        let ab = a.post(&format!("{b}/api/update/abort")).send_empty().map_err(|x| x.to_string()).and_then(|r| answer(r, "abort").map(|_| ()));
        return Err(match ab {
            Ok(()) => format!("{e} The old web app stays."),
            Err(x) => format!("{e} Abort failed too ({x})."),
        });
    }
    let now = version(host)?.ok_or("PA.VER is missing after the commit.")?;
    if now.version != ver.version || now.files != ver.files {
        return Err(format!("The unit reads back version {}, not {}.", now.version, ver.version));
    }
    Ok(now)
}
