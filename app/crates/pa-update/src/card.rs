//! Single files on the unit's SD card (docs/DEVICE-WEB.md): `GET /<NAME>` for a file of the web app, and
//! `PUT /api/file/<NAME>.PAV` for a clip. The firmware has no list, delete, eject or format yet.
use crate::unit::{agent, answer, base};
use crate::{sign, webapp};
use serde_json::Value;
use sha2::{Digest, Sha256};

const MOST: u64 = 64 * 1024 * 1024;

pub fn sha256_hex(b: &[u8]) -> String {
    sign::hex(&Sha256::digest(b))
}

/// The bytes of one file. `want`: its size and sha256 in PA.VER, checked.
pub fn get(host: &str, name: &str, want: Option<&webapp::CardFile>) -> Result<Vec<u8>, String> {
    if !webapp::is_83(name) {
        return Err(format!("{name} is not a card file name"));
    }
    let mut r = agent().get(&format!("{}/{name}", base(host)?)).call().map_err(|e| format!("Unit not reachable ({e})."))?;
    if r.status().as_u16() != 200 {
        return Err(format!("{name}: HTTP {}", r.status().as_u16()));
    }
    let b = r.body_mut().with_config().limit(MOST).read_to_vec().map_err(|e| format!("{name}: {e}"))?;
    if let Some(w) = want {
        if b.len() as u64 != w.bytes || !sha256_hex(&b).eq_ignore_ascii_case(&w.sha256) {
            return Err(format!("{name} does not match PA.VER."));
        }
    }
    Ok(b)
}

/// Put one clip on the card. The size and sha256 the unit wrote must be the file's.
pub fn put_clip(host: &str, name: &str, bytes: &[u8]) -> Result<(), String> {
    if !webapp::is_83(name) || !name.ends_with(".PAV") {
        return Err("Clips only: 8 letters or digits, then .PAV.".into());
    }
    let r = agent().put(&format!("{}/api/file/{name}", base(host)?)).header("Content-Type", "application/octet-stream").send(bytes).map_err(|e| format!("{name}: {e}"))?;
    let v = answer(r, name)?;
    let sha = v.get("sha256").and_then(Value::as_str).unwrap_or("");
    let size = v.get("size").and_then(Value::as_u64).unwrap_or(u64::MAX);
    if size != bytes.len() as u64 || !sha.eq_ignore_ascii_case(&sha256_hex(bytes)) {
        return Err(format!("{name}: the unit wrote something else."));
    }
    Ok(())
}

/// The firmware file onto the card (docs/DEVICE-WEB.md "Firmware"). The unit reads it back before it takes it.
pub fn put_firmware(host: &str, bytes: &[u8]) -> Result<Value, String> {
    let r = agent().put(&format!("{}/api/file/FW.PAF", base(host)?)).header("Content-Type", "application/octet-stream").send(bytes).map_err(|e| format!("Firmware file: {e}"))?;
    answer(r, "Firmware file")
}

/// One step of the firmware update: `""` and GET for its state, else POST `/check`, `/start/3`, `/back`, `/seen`.
pub fn firmware(host: &str, step: &str, post: bool) -> Result<Value, String> {
    if !step.bytes().all(|c| c.is_ascii_alphanumeric() || c == b'/') || (!step.is_empty() && !step.starts_with('/')) {
        return Err("Bad step.".into());
    }
    let url = format!("{}/api/fw{step}", base(host)?);
    let wait = Some(std::time::Duration::from_secs(4));
    let r = if post { agent().post(&url).config().timeout_global(wait).build().send_empty() } else { agent().get(&url).config().timeout_global(wait).build().call() };
    let mut r = r.map_err(|e| format!("The unit does not answer: {e}."))?;
    let st = r.status().as_u16();
    let v: Value = serde_json::from_slice(&r.body_mut().with_config().limit(16 * 1024).read_to_vec().map_err(|e| e.to_string())?).unwrap_or(Value::Null);
    if st == 200 && v.get("ok").and_then(Value::as_bool) == Some(true) {
        return Ok(v);
    }
    Err(match v.get("error").and_then(Value::as_str) {
        Some("another client drives the unit") => "Another page drives the unit. Close it.".into(),
        _ if st == 404 => "This firmware takes no updates yet.".into(),
        Some(e) => e.to_string(), // the unit's own reason
        None => format!("HTTP {st}."),
    })
}

#[cfg(test)]
#[allow(clippy::unwrap_used)]
mod tests {
    use super::*;
    use std::io::{Read, Write};
    use std::net::TcpListener;

    /// One request to a fake unit on 127.0.0.1: (host, thread giving back what it was sent).
    fn fake(reply: Vec<u8>, body: usize) -> (String, std::thread::JoinHandle<Vec<u8>>) {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let host = l.local_addr().unwrap().to_string();
        let t = std::thread::spawn(move || {
            let (mut s, _) = l.accept().unwrap();
            let (mut got, mut b) = (Vec::new(), [0u8; 4096]);
            loop {
                let n = s.read(&mut b).unwrap();
                got.extend_from_slice(&b[..n]);
                let head = got.windows(4).position(|w| w == b"\r\n\r\n");
                if n == 0 || head.is_some_and(|h| got.len() >= h + 4 + body) {
                    break;
                }
            }
            s.write_all(&reply).unwrap();
            got
        });
        (host, t)
    }
    fn http(status: &str, body: &[u8]) -> Vec<u8> {
        let mut v = format!("HTTP/1.1 {status}\r\nContent-Length: {}\r\nConnection: close\r\n\r\n", body.len()).into_bytes();
        v.extend_from_slice(body);
        v
    }

    #[test]
    fn firmware_steps_and_the_unit_s_own_reason() {
        let (h, t) = fake(http("200 OK", br#"{"ok":true,"stage":"copy","pct":4}"#), 0);
        assert_eq!(firmware(&h, "", false).unwrap()["stage"], "copy");
        assert!(t.join().unwrap().starts_with(b"GET /api/fw HTTP/1.1"));
        let (h, t) = fake(http("409 Conflict", br#"{"ok":false,"error":"Output is on."}"#), 0);
        assert_eq!(firmware(&h, "/start/3", true).unwrap_err(), "Output is on.");
        assert!(t.join().unwrap().starts_with(b"POST /api/fw/start/3 HTTP/1.1"));
        assert!(firmware("127.0.0.1:1", "/../x", true).is_err());
    }
    #[test]
    fn a_file_is_checked_against_the_version_file() {
        // sha256 of "abc", FIPS 180-2
        let f = webapp::CardFile { file: "APP.JS".into(), bytes: 3, sha256: "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad".into() };
        let (h, t) = fake(http("200 OK", b"abc"), 0);
        assert_eq!(get(&h, "APP.JS", Some(&f)).unwrap(), b"abc");
        assert!(t.join().unwrap().starts_with(b"GET /APP.JS HTTP/1.1"));
        let (h, _t) = fake(http("200 OK", b"abd"), 0);
        assert!(get(&h, "APP.JS", Some(&f)).unwrap_err().contains("does not match"));
        let (h, _t) = fake(http("404 Not Found", b""), 0);
        assert!(get(&h, "APP.JS", None).unwrap_err().contains("404"));
        assert!(get("127.0.0.1:1", "../X.JS", None).is_err());
    }

    #[test]
    fn a_clip_is_checked_after_it_is_written() {
        let ok = format!("{{\"ok\":true,\"sha256\":\"{}\",\"size\":4}}", sha256_hex(b"clip"));
        let (h, t) = fake(http("200 OK", ok.as_bytes()), 4);
        put_clip(&h, "INTRO.PAV", b"clip").unwrap();
        let sent = t.join().unwrap();
        assert!(sent.starts_with(b"PUT /api/file/INTRO.PAV HTTP/1.1") && sent.ends_with(b"clip"));
        let (h, _t) = fake(http("200 OK", ok.as_bytes()), 4);
        assert!(put_clip(&h, "INTRO.PAV", b"clop").unwrap_err().contains("something else"));
        let (h, _t) = fake(http("409 Conflict", b"{\"ok\":false,\"error\":\"another client drives the unit\"}"), 4);
        assert!(put_clip(&h, "INTRO.PAV", b"clip").unwrap_err().contains("Another page"));
        let (h, _t) = fake(http("409 Conflict", b"{\"ok\":false,\"error\":\"another PC is updating\"}"), 4);
        assert_eq!(put_firmware(&h, b"file").unwrap_err(), "Firmware file: another PC is updating.");
        assert!(put_clip("127.0.0.1:1", "FONTS.BIN", b"x").unwrap_err().starts_with("Clips only"));
    }
}
