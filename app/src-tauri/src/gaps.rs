//! Commands of the mockups' last parts: free disk space, the firmware file check, single files on the unit's card.
//! - `disk_free() -> bytes`: the disk of the recordings folder
//! - `firmware_pick() -> {file, build, images} | null`: asks for a .pafw file and checks it. Nothing is sent.
//! - `card_files({host}) -> PaVer | null`, `card_get({host, name}) -> base64`, `card_put({host, name, base64})`
use pa_update::{card, fwfile, patch, sign, unit, webapp};
use serde_json::{json, Value};
use tauri::Runtime;
use tauri_plugin_dialog::DialogExt;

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
pub async fn firmware_pick<R: Runtime>(app: tauri::AppHandle<R>) -> Result<Option<Value>, String> {
    run(move || {
        let Some(p) = app.dialog().file().set_title("Firmware file").add_filter("Firmware", &["pafw"]).blocking_pick_file() else { return Ok(None) };
        let p = p.into_path().map_err(|e| format!("Not a local path: {e}."))?;
        let f = fwfile::check(&p, sign::PUBLIC_KEY)?;
        let name = p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
        Ok(Some(json!({ "file": name, "build": f.build, "images": f.images })))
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
