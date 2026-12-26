//! Commands of the mockups' last parts: free disk space, firmware updates, single files on the unit's card.
//! - `disk_free() -> bytes`: the disk of the recordings folder
//! - `fw_call({host, path, post})`, `fw_put({host, base64})`: the update over the network (docs/DEVICE-WEB.md)
//! - `fw_usb() -> {version, loader} | null`, `fw_usb_update({base64, loader})`: the same file into the loader over USB
//! - `card_files({host}) -> PaVer | null`, `card_get({host, name}) -> base64`, `card_put({host, name, base64})`
use pa_update::{card, fwfile, fwusb, patch, unit, webapp};
use serde_json::{json, Value};
use tauri::{Emitter, Runtime};

async fn run<T: Send + 'static>(f: impl FnOnce() -> Result<T, String> + Send + 'static) -> Result<T, String> {
    tauri::async_runtime::spawn_blocking(f).await.map_err(|e| e.to_string())?
}

#[tauri::command]
pub async fn disk_free() -> Result<u64, String> {
    run(|| {
        let dir = crate::rec_dir();
        // The folder is made at the first recording: until then its nearest parent is on the same disk.
        let at = dir.ancestors().find(|p| p.is_dir()).ok_or("No recordings folder.")?;
        patch::free_bytes(at).ok_or_else(|| "The system does not say.".into())
    })
    .await
}

#[tauri::command]
pub async fn fw_call(host: String, path: String, post: bool) -> Result<Value, String> {
    run(move || card::firmware(&host, &path, post)).await
}

#[tauri::command]
pub async fn fw_put(host: String, base64: String) -> Result<Value, String> {
    run(move || card::put_firmware(&host, &crate::desktop::decode_base64(&base64)?)).await
}

/// The unit's loader on USB: {version, loader} or null.
#[tauri::command]
pub async fn fw_usb() -> Result<Option<Value>, String> {
    run(|| {
        let Some(mut l) = pa_usb::Loader::open()? else { return Ok(None) };
        let i = fwusb::info(&mut l)?; // it also keeps the loader from starting the firmware
        Ok(Some(json!({ "version": if i.good { i.version } else { String::new() }, "loader": i.loader })))
    })
    .await
}

/// A firmware file over USB. loader: only the second loader. Events `fw://progress` with the percent.
#[tauri::command]
pub async fn fw_usb_update<R: Runtime>(app: tauri::AppHandle<R>, base64: String, loader: bool) -> Result<String, String> {
    run(move || {
        let b = crate::desktop::decode_base64(&base64)?;
        let f = fwfile::check(&b)?;
        let mut d = pa_usb::wait(3000)?;
        if loader {
            return fwusb::update_loader(d, &f, || {
                std::thread::sleep(std::time::Duration::from_millis(700)); // the old one is off the bus
                pa_usb::wait(10_000)
            })
            .map(|v| v.to_string());
        }
        fwusb::update(&mut d, &f, |p| {
            let _ = app.emit("fw://progress", p);
        })
    })
    .await
}

#[tauri::command]
pub async fn card_files(host: String) -> Result<Option<webapp::PaVer>, String> {
    run(move || unit::version(&host)).await
}

#[tauri::command]
pub async fn card_get(host: String, name: String) -> Result<String, String> {
    run(move || {
        let v = unit::version(&host)?;
        let want = v.as_ref().and_then(|v| v.files.iter().find(|f| f.file == name));
        card::get(&host, &name, want).map(|b| base64(&b))
    })
    .await
}

#[tauri::command]
pub async fn card_put(host: String, name: String, base64: String) -> Result<(), String> {
    run(move || card::put_clip(&host, &name, &crate::desktop::decode_base64(&base64)?)).await
}

fn base64(b: &[u8]) -> String {
    const A: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut s = String::with_capacity(b.len().div_ceil(3) * 4);
    for c in b.chunks(3) {
        let n = c.iter().fold(0u32, |a, &x| a << 8 | u32::from(x)) << (8 * (3 - c.len()));
        for i in 0..4 {
            s.push(if i <= c.len() { A[(n >> (18 - 6 * i) & 63) as usize] as char } else { '=' });
        }
    }
    s
}

#[cfg(test)]
mod tests {
    use super::base64;
    #[test]
    fn base64_as_rfc_4648_and_back() {
        for (a, b) in [("", ""), ("f", "Zg=="), ("fo", "Zm8="), ("foo", "Zm9v"), ("foobar", "Zm9vYmFy")] {
            assert_eq!(base64(a.as_bytes()), b);
        }
        let all: Vec<u8> = (0..=255).collect();
        assert_eq!(crate::desktop::decode_base64(&base64(&all)), Ok(all));
    }
}
