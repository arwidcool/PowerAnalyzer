//! The update check and download (BetterSPICE `bs-update/src/net.rs`, its "first source": one small signed file).
//!
//! The update server holds `latest.json` and its Ed25519 signature `latest.json.sig` (the same key as the patches):
//!
//!   {"format": 1, "app": "poweranalyzer", "version": "0.1.1", "commit": "abc1234", "date": "2026-12-21", "notes": "...",
//!    "webapp": "0.1.1", "download_base": "<SITE>/0.1.1",
//!    "packages": [{"asset": "PowerAnalyzer-0.1.1-Windows-Patch.exe", "platform": "windows-x64", "kind": "patch",
//!                  "min_from": "0.1.0", "size": n, "sha256": "64 hex"},
//!                 {"asset": "PowerAnalyzer-0.1.1-Windows-Setup.exe", "platform": "windows-x64", "kind": "setup", ...}]}
//!
//! `webapp` is the version of the web app the package carries (the install's `webapp/` folder). The packages are
//! downloaded from `download_base`, which must lie inside the server's folder. No token: the files are public.
//! PA_UPDATE_SITE replaces the server for tests, for a loopback address only.
use serde::{Deserialize, Serialize};
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::time::Duration;

use crate::{patch, sign, version, APP};

/// The update server's folder. OWNER DECISION: there is no server yet. Until there is, this placeholder makes every
/// check answer "No update server yet" (the `.invalid` name never resolves). Replace it with the real folder, e.g.
/// "https://<your site>/poweranalyzer/update", and put latest.json, latest.json.sig and the packages there.
pub const SITE: &str = "https://update-server.invalid/poweranalyzer";
const LATEST: &str = "latest.json";
const LATEST_SIGNATURE: &str = "latest.json.sig";
const UA: &str = "PowerAnalyzer-Update";
/// A dropped connection is resumed; this many tries in a row without a new byte end the download.
const DOWNLOAD_TRIES: u32 = 6;
/// The most of latest.json or its signature kept in memory.
const MAX_ANSWER: u64 = 1024 * 1024;

/// True only when the host of `v` is exactly a loopback address (BetterSPICE `is_local_base`).
pub fn is_local(v: &str) -> bool {
    let Some(rest) = v.strip_prefix("http://") else { return false };
    let host_end = rest.find(['/', '?', '#']).unwrap_or(rest.len());
    let auth = &rest[..host_end];
    if auth.contains('@') {
        return false;
    }
    let (host, rest) = if auth.starts_with('[') {
        match auth.find(']') {
            Some(i) => (&auth[..=i], &auth[i + 1..]),
            None => return false,
        }
    } else {
        match auth.find(':') {
            Some(i) => (&auth[..i], &auth[i..]),
            None => (auth, ""),
        }
    };
    let port_ok = rest.is_empty() || (rest.len() > 1 && rest.starts_with(':') && rest[1..].bytes().all(|c| c.is_ascii_digit()));
    port_ok && matches!(host, "127.0.0.1" | "localhost" | "[::1]")
}

/// The server folder in use: PA_UPDATE_SITE when it is a loopback address (tests), else [`SITE`].
pub fn site_base() -> String {
    match std::env::var("PA_UPDATE_SITE") {
        Ok(v) if is_local(&v) => v.trim_end_matches('/').to_string(),
        _ => SITE.to_string(),
    }
}

/// True while [`SITE`] is still the placeholder and no test server is set.
pub fn no_server() -> bool {
    site_base() == SITE && SITE.contains(".invalid")
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct ManifestPackage {
    pub asset: String,
    pub platform: String,
    /// patch, setup
    pub kind: String,
    #[serde(default)]
    pub min_from: String,
    pub size: u64,
    pub sha256: String,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Manifest {
    pub format: u32,
    pub app: String,
    pub version: String,
    #[serde(default)]
    pub commit: String,
    #[serde(default)]
    pub date: String,
    #[serde(default)]
    pub notes: String,
    /// the web app version this package carries
    #[serde(default)]
    pub webapp: String,
    #[serde(default)]
    pub download_base: String,
    pub packages: Vec<ManifestPackage>,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Package {
    pub asset: String,
    pub platform: String,
    pub kind: String,
    pub size: u64,
    pub sha256: String,
    #[serde(skip)]
    pub url: String,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Update {
    pub version: String,
    pub date: String,
    pub commit: String,
    pub notes: String,
    pub webapp: String,
    /// None: this version exists, but not as something this copy can install
    pub package: Option<Package>,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct CheckResult {
    /// false only when the server could not be asked or its answer is not trusted
    pub ok: bool,
    pub update: Option<Update>,
    /// the newest version on the server
    pub latest: String,
    /// the web app version of the newest package
    #[serde(default)]
    pub webapp: String,
    pub error: String,
    #[serde(default)]
    pub source: String,
}

fn agent(body_timeout_s: u64, url: &str) -> ureq::Agent {
    let tls = ureq::tls::TlsConfig::builder().root_certs(ureq::tls::RootCerts::PlatformVerifier).build();
    let mut cfg = ureq::Agent::config_builder();
    if is_local(url) {
        cfg = cfg.proxy(None);
    }
    cfg.tls_config(tls)
        .http_status_as_error(false)
        .timeout_connect(Some(Duration::from_secs(15)))
        .timeout_recv_response(Some(Duration::from_secs(30)))
        .timeout_recv_body(Some(Duration::from_secs(body_timeout_s)))
        .build()
        .new_agent()
}

type Resp = ureq::http::Response<ureq::Body>;

fn open(url: &str, start: u64, body_timeout_s: u64) -> Result<Resp, String> {
    let mut q = agent(body_timeout_s, url).get(url).header("User-Agent", UA);
    if start > 0 {
        q = q.header("Range", &format!("bytes={start}-"));
    }
    q.call().map_err(|e| e.to_string())
}

fn small_get(url: &str) -> Result<Vec<u8>, String> {
    let mut r = open(url, 0, 30)?;
    let st = r.status().as_u16();
    if st != 200 {
        return Err(format!("{url}: HTTP {st}"));
    }
    r.body_mut().with_config().limit(MAX_ANSWER).read_to_vec().map_err(|e| e.to_string())
}

/// This copy's package: the patch when it reaches this version, else the setup.
pub fn choose<'a>(packages: &'a [ManifestPackage], platform: &str, current: &str) -> Option<&'a ManifestPackage> {
    let mine: Vec<_> = packages.iter().filter(|p| p.platform == platform).collect();
    mine.iter().find(|p| p.kind == "patch" && !version::newer(&p.min_from, current)).or_else(|| mine.iter().find(|p| p.kind == "setup")).copied()
}

/// Read and check `latest.json` (its signature by `public_key`, this app, the download folder).
pub fn parse_latest(text: &[u8], signature: &[u8], public_key: &str, base: &str) -> Result<Manifest, String> {
    if !sign::verify(text, String::from_utf8_lossy(signature).trim(), public_key) {
        return Err("the update file's signature does not match. Nothing is offered".into());
    }
    let mut m: Manifest = serde_json::from_slice(text).map_err(|e| format!("the update file can't be read ({e})"))?;
    if m.app != APP || m.format != 1 || m.version.is_empty() {
        return Err("the update file is not for this app".into());
    }
    if m.download_base.is_empty() {
        m.download_base = base.to_string();
    }
    let dl = m.download_base.trim_end_matches('/');
    if !(dl == base || dl.starts_with(&format!("{base}/"))) || dl.contains("..") {
        return Err("the update file names a download folder outside the update server".into());
    }
    Ok(m)
}

/// Is there a newer version than `current` for `platform`?
pub fn check(current: &str, platform: &str, public_key: &str) -> CheckResult {
    let mut out = CheckResult { source: "site".into(), ..Default::default() };
    if no_server() {
        out.error = "No update server yet.".into();
        return out;
    }
    let base = site_base();
    let got = small_get(&format!("{base}/{LATEST}")).and_then(|t| small_get(&format!("{base}/{LATEST_SIGNATURE}")).map(|s| (t, s)));
    let (text, sig) = match got {
        Ok(x) => x,
        Err(e) => {
            out.error = format!("Update server not reachable ({e}).");
            return out;
        }
    };
    let m = match parse_latest(&text, &sig, public_key, &base) {
        Ok(m) => m,
        Err(e) => {
            out.error = e;
            return out;
        }
    };
    out.ok = true;
    out.latest = m.version.clone();
    out.webapp = m.webapp.clone();
    if !version::newer(&m.version, current) {
        return out;
    }
    let dl = m.download_base.trim_end_matches('/').to_string();
    let package = choose(&m.packages, platform, current).and_then(|p| {
        if p.asset.contains(['/', '\\']) || p.asset.contains("..") {
            return None;
        }
        Some(Package { asset: p.asset.clone(), platform: p.platform.clone(), kind: p.kind.clone(), size: p.size, sha256: p.sha256.to_lowercase(), url: format!("{dl}/{}", p.asset) })
    });
    out.update = Some(Update { version: m.version, date: m.date, commit: m.commit, notes: m.notes, webapp: m.webapp, package });
    out
}

/// What does not match (empty: the file is the package).
pub fn verified(path: &Path, p: &Package) -> Vec<&'static str> {
    if !path.is_file() {
        return vec!["file"];
    }
    let mut bad = vec![];
    if std::fs::metadata(path).map(|m| m.len()).unwrap_or(0) != p.size {
        bad.push("size");
    }
    if patch::sha256_file(path).unwrap_or_default() != p.sha256 {
        bad.push("SHA-256");
    }
    bad
}

enum Fetch {
    Done,
    Retry(String),
    Hard(String),
    Cancelled,
}

fn fetch_into(part: &Path, p: &Package, progress: &mut impl FnMut(u64, u64), cancel: &impl Fn() -> bool) -> Fetch {
    let mut have = std::fs::metadata(part).map(|m| m.len()).unwrap_or(0);
    if have > p.size {
        let _ = std::fs::remove_file(part);
        have = 0;
    }
    if have == p.size {
        return Fetch::Done;
    }
    let mut r = match open(&p.url, have, 600) {
        Ok(r) => r,
        Err(e) => return Fetch::Retry(e),
    };
    let append = match r.status().as_u16() {
        206 if have > 0 => true,
        200 => false,
        416 if have > 0 => {
            let _ = std::fs::remove_file(part);
            return Fetch::Retry("the server could not resume the download".into());
        }
        s if s >= 500 || s == 429 => return Fetch::Retry(format!("HTTP {s}")),
        s => return Fetch::Hard(format!("HTTP {s}")),
    };
    if !append {
        have = 0;
    }
    let f = if append { std::fs::OpenOptions::new().append(true).open(part) } else { std::fs::File::create(part) };
    let mut f = match f {
        Ok(f) => f,
        Err(e) => return Fetch::Hard(format!("{}: {e}", part.display())),
    };
    let mut rd = r.body_mut().with_config().limit(u64::MAX).reader();
    let mut buf = vec![0u8; 256 * 1024];
    let mut done = have;
    loop {
        if cancel() {
            return Fetch::Cancelled;
        }
        let n = match rd.read(&mut buf) {
            Ok(n) => n,
            Err(e) => return Fetch::Retry(e.to_string()),
        };
        if n == 0 {
            break;
        }
        if let Err(e) = f.write_all(&buf[..n]) {
            return Fetch::Hard(format!("{}: {e}", part.display()));
        }
        done += n as u64;
        if done > p.size {
            return Fetch::Hard("the server sent more than the package's size".into());
        }
        progress(done, p.size);
    }
    let _ = f.sync_all();
    if done < p.size {
        return Fetch::Retry(format!("the connection ended at {done} of {} bytes", p.size));
    }
    Fetch::Done
}

/// The package in `folder`, checked. A dropped connection is resumed (6 tries in a row with no progress, each one
/// reported in the error when they run out); a file that doesn't check is fetched once more from the start, then refused.
pub fn download(p: &Package, folder: &Path, mut progress: impl FnMut(u64, u64), cancel: impl Fn() -> bool) -> Result<PathBuf, String> {
    std::fs::create_dir_all(folder).map_err(|e| format!("{}: {e}", folder.display()))?;
    let final_path = folder.join(&p.asset);
    if final_path.exists() {
        if verified(&final_path, p).is_empty() {
            progress(p.size, p.size);
            return Ok(final_path);
        }
        let _ = std::fs::remove_file(&final_path);
    }
    let part = folder.join(format!("{}.part", p.asset));
    let mut tries = 0;
    let mut fresh_start = false;
    loop {
        let before = std::fs::metadata(&part).map(|m| m.len()).unwrap_or(0);
        match fetch_into(&part, p, &mut progress, &cancel) {
            Fetch::Done => {}
            Fetch::Cancelled => {
                let _ = std::fs::remove_file(&part);
                return Err("Cancelled.".into());
            }
            Fetch::Hard(e) => {
                let _ = std::fs::remove_file(&part);
                return Err(format!("Download failed ({e})."));
            }
            Fetch::Retry(e) => {
                let after = std::fs::metadata(&part).map(|m| m.len()).unwrap_or(0);
                tries = if after > before { 1 } else { tries + 1 };
                if tries >= DOWNLOAD_TRIES {
                    return Err(format!("Download failed after {tries} tries ({e})."));
                }
                std::thread::sleep(Duration::from_millis(200 << tries.min(5)));
                continue;
            }
        }
        let bad = verified(&part, p);
        if bad.is_empty() {
            break;
        }
        let _ = std::fs::remove_file(&part);
        if fresh_start {
            return Err(format!("The download is not the release: {} does not match. It was deleted.", bad.join(", ")));
        }
        fresh_start = true;
    }
    std::fs::rename(&part, &final_path).map_err(|e| format!("{}: {e}", final_path.display()))?;
    if let Ok(rd) = std::fs::read_dir(folder) {
        for e in rd.flatten() {
            if e.path() != final_path {
                let _ = std::fs::remove_file(e.path());
            }
        }
    }
    Ok(final_path)
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::type_complexity)]
mod tests {
    use super::*;
    fn pk(asset: &str, kind: &str, min_from: &str) -> ManifestPackage {
        ManifestPackage { asset: asset.into(), platform: "windows-x64".into(), kind: kind.into(), min_from: min_from.into(), size: 1, sha256: "0".into() }
    }
    #[test]
    fn a_patch_when_it_reaches_this_version_else_the_setup() {
        let list = [pk("setup.exe", "setup", ""), pk("patch.exe", "patch", "0.2.0")];
        assert_eq!(choose(&list, "windows-x64", "0.2.0").map(|p| p.asset.as_str()), Some("patch.exe"));
        assert_eq!(choose(&list, "windows-x64", "0.1.0").map(|p| p.asset.as_str()), Some("setup.exe"));
        assert!(choose(&list, "linux-x86_64", "0.2.0").is_none());
    }
    #[test]
    fn only_exact_loopback_hosts_pass() {
        for ok in ["http://127.0.0.1:8080", "http://localhost:9000/api", "http://[::1]:5000", "http://localhost"] {
            assert!(is_local(ok), "{ok}");
        }
        for bad in ["http://localhost.evil.com", "http://127.0.0.1.nip.io", "http://localhost@evil.com", "https://localhost", "http://evil.com/localhost"] {
            assert!(!is_local(bad), "{bad}");
        }
    }
    #[test]
    fn latest_json_is_checked() {
        let (private, public) = sign::generate().unwrap();
        let base = "http://127.0.0.1:9/u";
        let text = br#"{"format":1,"app":"poweranalyzer","version":"0.1.1","webapp":"0.1.1","download_base":"http://127.0.0.1:9/u/0.1.1","packages":[]}"#;
        let sig = sign::sign(text, &private).unwrap();
        assert_eq!(parse_latest(text, sig.as_bytes(), &public, base).unwrap().webapp, "0.1.1");
        let (_, other) = sign::generate().unwrap();
        assert!(parse_latest(text, sig.as_bytes(), &other, base).unwrap_err().contains("signature"));
        let away = br#"{"format":1,"app":"poweranalyzer","version":"0.1.1","download_base":"http://127.0.0.1:9/elsewhere","packages":[]}"#;
        let sig2 = sign::sign(away, &private).unwrap();
        assert!(parse_latest(away, sig2.as_bytes(), &public, base).unwrap_err().contains("outside"));
    }
}
