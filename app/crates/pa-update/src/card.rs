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
        let (h, _t) = fake(http("409 Conflict", b"{\"ok\":false,\"error\":\"x\"}"), 4);
        assert!(put_clip(&h, "INTRO.PAV", b"clip").unwrap_err().contains("Another page"));
        assert!(put_clip("127.0.0.1:1", "FONTS.BIN", b"x").unwrap_err().starts_with("Clips only"));
    }
}
