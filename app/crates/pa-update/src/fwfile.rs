//! The firmware file `.pafw` (PROPOSED 12-22, the firmware session has not confirmed it): a zip with
//!   firmware.json   {"format": 1, "app": "poweranalyzer-firmware", "build": "26.313",
//!                    "images": [{"core": "main"|"display", "file": "MAIN.BIN", "bytes": n, "crc32": "8 hex", "sha256": "64 hex"}]}
//!   firmware.sig    Ed25519 signature of firmware.json's exact bytes, by the release key (`sign`)
//!   the two images
//! Both cores are always in it: one image alone locks the board up. This only checks a file, nothing sends it.
use crate::sign;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::io::{Read, Write};
use std::path::Path;

const APP: &str = "poweranalyzer-firmware";
const LIST: &str = "firmware.json";
const SIG: &str = "firmware.sig";
/// The CH32H417's flash: no image can be larger.
const FLASH: u64 = 960 * 1024;

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq)]
pub struct Image {
    pub core: String,
    pub file: String,
    pub bytes: u64,
    pub crc32: String,
    pub sha256: String,
}

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq)]
pub struct Firmware {
    pub format: u32,
    pub app: String,
    pub build: String,
    pub images: Vec<Image>,
}

/// CRC-32 (IEEE 802.3), as zip and the usual tools print it.
pub fn crc32(b: &[u8]) -> u32 {
    !b.iter().fold(!0u32, |c, &x| (0..8).fold(c ^ u32::from(x), |c, _| if c & 1 == 1 { c >> 1 ^ 0xEDB8_8320 } else { c >> 1 }))
}

fn image(core: &str, file: &str, b: &[u8]) -> Image {
    Image { core: core.into(), file: file.into(), bytes: b.len() as u64, crc32: format!("{:08X}", crc32(b)), sha256: sign::hex(&Sha256::digest(b)) }
}

/// Write a firmware file from the two images.
pub fn make(build: &str, main: &[u8], display: &[u8], private_key: &str, out: &Path) -> Result<Firmware, String> {
    let f = Firmware { format: 1, app: APP.into(), build: build.into(), images: vec![image("main", "MAIN.BIN", main), image("display", "DISPLAY.BIN", display)] };
    let text = serde_json::to_vec_pretty(&f).map_err(|e| e.to_string())?;
    let sig = sign::sign(&text, private_key)?;
    let mut z = zip::ZipWriter::new(std::fs::File::create(out).map_err(|e| format!("{}: {e}", out.display()))?);
    let o = zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
    for (n, b) in [(LIST, &text[..]), (SIG, sig.as_bytes()), ("MAIN.BIN", main), ("DISPLAY.BIN", display)] {
        z.start_file(n, o).map_err(|e| e.to_string())?;
        z.write_all(b).map_err(|e| e.to_string())?;
    }
    z.finish().map_err(|e| e.to_string())?;
    Ok(f)
}

/// Check a firmware file: the signature first, then every image against the signed list.
pub fn check(path: &Path, public_key: &str) -> Result<Firmware, String> {
    let bad = || "Not a firmware file.".to_string();
    let mut z = zip::ZipArchive::new(std::fs::File::open(path).map_err(|e| format!("Not read: {e}."))?).map_err(|_| bad())?;
    let mut member = |n: &str, most: u64| -> Result<Vec<u8>, String> {
        let mut b = Vec::new();
        z.by_name(n).map_err(|_| bad())?.take(most + 1).read_to_end(&mut b).map_err(|_| format!("{n} is damaged."))?;
        if b.len() as u64 > most { Err(format!("{n} is too large.")) } else { Ok(b) }
    };
    let text = member(LIST, 64 * 1024)?;
    let sig = member(SIG, 4096)?;
    if !sign::verify(&text, &String::from_utf8_lossy(&sig), public_key) {
        return Err("The signature does not match.".into());
    }
    let f: Firmware = serde_json::from_slice(&text).map_err(|_| bad())?;
    if f.app != APP {
        return Err(bad());
    }
    if f.format != 1 {
        return Err("Newer file format. Update the app.".into());
    }
    let count = |c: &str| f.images.iter().filter(|i| i.core == c).count();
    if f.images.len() != 2 || count("main") != 1 || count("display") != 1 {
        return Err("One image is missing. Both cores are needed.".into());
    }
    for i in &f.images {
        let b = member(&i.file, FLASH)?;
        let now = image(&i.core, &i.file, &b);
        if b.is_empty() || now.bytes != i.bytes || !now.sha256.eq_ignore_ascii_case(&i.sha256) || !now.crc32.eq_ignore_ascii_case(&i.crc32) {
            return Err(format!("{} is damaged.", i.file));
        }
    }
    Ok(f)
}

#[cfg(test)]
#[allow(clippy::unwrap_used)]
mod tests {
    use super::*;

    fn tmp(n: &str) -> std::path::PathBuf {
        std::env::temp_dir().join(format!("pafw-{}-{n}.pafw", std::process::id()))
    }
    /// A zip with these members.
    fn zip_of(p: &Path, m: &[(&str, &[u8])]) {
        let mut z = zip::ZipWriter::new(std::fs::File::create(p).unwrap());
        for (n, b) in m {
            z.start_file(*n, zip::write::SimpleFileOptions::default()).unwrap();
            z.write_all(b).unwrap();
        }
        z.finish().unwrap();
    }

    #[test]
    fn crc_check_value() {
        assert_eq!(crc32(b"123456789"), 0xCBF4_3926); // the catalogue's check value
        assert_eq!(crc32(b""), 0);
    }

    #[test]
    fn a_good_file_passes_and_another_key_does_not() {
        let (private, public) = sign::generate().unwrap();
        let p = tmp("good");
        make("26.313", b"main image", b"display image", &private, &p).unwrap();
        let f = check(&p, &public).unwrap();
        assert_eq!((f.build.as_str(), f.images.len(), f.images[0].bytes), ("26.313", 2, 10));
        assert_eq!(check(&p, &sign::generate().unwrap().1).unwrap_err(), "The signature does not match.");
        std::fs::remove_file(&p).unwrap();
    }

    #[test]
    fn a_changed_image_a_changed_list_and_a_lone_core_are_refused() {
        let (private, public) = sign::generate().unwrap();
        let p = tmp("bad");
        let f = make("26.313", b"main image", b"display image", &private, &p).unwrap();
        let text = serde_json::to_vec_pretty(&f).unwrap();
        let sig = sign::sign(&text, &private).unwrap();
        zip_of(&p, &[(LIST, &text), (SIG, sig.as_bytes()), ("MAIN.BIN", b"main imagE"), ("DISPLAY.BIN", b"display image")]);
        assert_eq!(check(&p, &public).unwrap_err(), "MAIN.BIN is damaged.");
        let other = String::from_utf8(text.clone()).unwrap().replace("26.313", "26.999");
        zip_of(&p, &[(LIST, other.as_bytes()), (SIG, sig.as_bytes()), ("MAIN.BIN", b"main image"), ("DISPLAY.BIN", b"display image")]);
        assert_eq!(check(&p, &public).unwrap_err(), "The signature does not match.");
        let lone = serde_json::to_vec(&Firmware { images: f.images[..1].to_vec(), ..f }).unwrap();
        let sig = sign::sign(&lone, &private).unwrap();
        zip_of(&p, &[(LIST, &lone), (SIG, sig.as_bytes()), ("MAIN.BIN", b"main image")]);
        assert_eq!(check(&p, &public).unwrap_err(), "One image is missing. Both cores are needed.");
        std::fs::write(&p, b"not a zip").unwrap();
        assert_eq!(check(&p, &public).unwrap_err(), "Not a firmware file.");
        std::fs::remove_file(&p).unwrap();
    }
}
