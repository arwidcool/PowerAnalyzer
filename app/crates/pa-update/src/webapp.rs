//! The web app for the unit's SD card: its version file `PA.VER` (written by `scripts/pack-device.mjs`):
//!   {"app": "PowerAnalyzer", "version": "0.1.0", "built": "<ISO time>", "files": [{"file": "APP.JS", "bytes": n, "sha256": "64 hex"}, ...]}
//! `PA.VER` itself is not in `files`. Names are 8.3, upper case.
use serde::{Deserialize, Serialize};
use std::path::Path;

pub const VERSION_FILE: &str = "PA.VER";
/// The folder of an install that holds the web app (a copy of `dist-sd`).
pub const DIR: &str = "webapp";

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq)]
pub struct CardFile {
    pub file: String,
    pub bytes: u64,
    pub sha256: String,
}

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq)]
pub struct PaVer {
    pub app: String,
    pub version: String,
    #[serde(default)]
    pub built: String,
    pub files: Vec<CardFile>,
}

/// An 8.3 name the unit's FAT32 reader takes: 1-8 letters or digits, a dot, 1-3 letters or digits, upper case.
pub fn is_83(name: &str) -> bool {
    let Some((stem, ext)) = name.split_once('.') else { return false };
    let ok = |s: &str, n: usize| !s.is_empty() && s.len() <= n && s.bytes().all(|b| b.is_ascii_uppercase() || b.is_ascii_digit());
    ok(stem, 8) && ok(ext, 3)
}

pub fn parse(text: &[u8]) -> Result<PaVer, String> {
    let v: PaVer = serde_json::from_slice(text).map_err(|e| format!("PA.VER can't be read ({e})"))?;
    if v.app != "PowerAnalyzer" || v.version.is_empty() {
        return Err("PA.VER is not a PowerAnalyzer web app".into());
    }
    for f in &v.files {
        if !is_83(&f.file) || f.file == VERSION_FILE {
            return Err(format!("PA.VER names a file the card can't hold: {}", f.file));
        }
        if f.sha256.len() != 64 || !f.sha256.bytes().all(|b| b.is_ascii_hexdigit()) {
            return Err(format!("PA.VER has no sha256 for {}", f.file));
        }
    }
    Ok(v)
}

/// The web app in `dir`, every file checked against its `PA.VER`. Returns the version file's bytes too (they go to
/// the unit exactly as they are).
pub fn read_checked(dir: &Path) -> Result<(PaVer, Vec<u8>), String> {
    let text = std::fs::read(dir.join(VERSION_FILE)).map_err(|e| format!("{}: {e}", dir.join(VERSION_FILE).display()))?;
    let v = parse(&text)?;
    for f in &v.files {
        let p = dir.join(&f.file);
        let size = std::fs::metadata(&p).map_err(|e| format!("{}: {e}", p.display()))?.len();
        let sha = crate::patch::sha256_file(&p).map_err(|e| format!("{}: {e}", p.display()))?;
        if size != f.bytes || sha != f.sha256 {
            return Err(format!("{} does not match PA.VER", f.file));
        }
    }
    Ok((v, text))
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::type_complexity)]
mod tests {
    use super::*;
    #[test]
    fn names() {
        for ok in ["APP.JS", "INDEX.HTM", "BAR400.WF2", "PA.VER", "A.B"] {
            assert!(is_83(ok), "{ok}");
        }
        for bad in ["app.js", "TOOLONGNAME.JS", "APP.JSON", "APP", ".JS", "A B.JS", "../X.JS", "A/B.JS"] {
            assert!(!is_83(bad), "{bad}");
        }
    }
    #[test]
    fn version_file() {
        let good = br#"{"app":"PowerAnalyzer","version":"0.1.0","files":[{"file":"APP.JS","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]}"#;
        assert_eq!(parse(good).unwrap().files[0].bytes, 3);
        assert!(parse(br#"{"app":"Other","version":"1","files":[]}"#).is_err());
        assert!(parse(br#"{"app":"PowerAnalyzer","version":"1","files":[{"file":"../A.JS","bytes":1,"sha256":"x"}]}"#).is_err());
    }
}
