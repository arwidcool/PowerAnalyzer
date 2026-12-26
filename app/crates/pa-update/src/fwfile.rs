//! The firmware file `.pafw`, made by firmware/main-h417/tools/fw_file.py: one head of 512 B, then the parts, each with its
//! SHA-256 (layout: firmware/main-h417/include/fw_file.h). Here for the USB way; over the network the page and the unit check it.
//! It has no signature: the hashes find damage, they do not say who made it.
use sha2::{Digest, Sha256};

pub const BOARD: &str = "SMU-MAIN-V1";
const HEAD: usize = 512;
const MAX: usize = 1024 * 1024;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Display = 1,
    Main,
    Panel,
    Loader,
    Pictures,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Part<'a> {
    pub kind: Kind,
    pub version: String,
    pub data: &'a [u8],
}

#[derive(Clone, Debug, PartialEq)]
pub struct Firmware<'a> {
    pub version: String,
    pub parts: Vec<Part<'a>>,
}

impl<'a> Firmware<'a> {
    pub fn part(&self, kind: Kind) -> Option<&'a [u8]> {
        self.parts.iter().find(|p| p.kind == kind).map(|p| p.data)
    }
}

fn u32at(b: &[u8], at: usize) -> u32 {
    b.get(at..at + 4).map_or(0, |w| w.iter().rev().fold(0, |a, &x| a << 8 | u32::from(x)))
}
fn text(b: &[u8]) -> String {
    b.iter().take_while(|&&c| c != 0).map(|&c| char::from(c)).collect()
}

/// The chip's CRC unit: 32-bit words, polynomial 0x04C11DB7, start 0xFFFFFFFF, no reflection.
pub fn crc_words(b: &[u8]) -> u32 {
    b.chunks(4).fold(!0u32, |c, w| (0..32).fold(c ^ u32at(w, 0), |c, _| if c >> 31 == 1 { c << 1 ^ 0x04C1_1DB7 } else { c << 1 }))
}

/// Check a whole file.
pub fn check(b: &[u8]) -> Result<Firmware<'_>, String> {
    if b.len() < HEAD || !b.starts_with(b"PAFW") {
        return Err("Not a firmware file.".into());
    }
    let damaged = || "File damaged.".to_string();
    if u32at(b, HEAD - 4) != crc_words(&b[..HEAD - 4]) {
        return Err(damaged());
    }
    if u32at(b, 4) != 1 {
        return Err("File too new. Update the app.".into());
    }
    if text(&b[16..32]) != BOARD {
        return Err("File is for another board.".into());
    }
    if u32at(b, 8) as usize != b.len() || b.len() > MAX {
        return Err("File cut short.".into());
    }
    let (n, mut end, mut parts) = (u32at(b, 12) as usize, HEAD, Vec::new());
    if n == 0 || n > 5 {
        return Err(damaged());
    }
    for h in b[72..].chunks(72).take(n) {
        let (off, len) = (u32at(h, 4) as usize, u32at(h, 8) as usize);
        let kind = [Kind::Display, Kind::Main, Kind::Panel, Kind::Loader, Kind::Pictures].into_iter().find(|&k| k as u32 == u32at(h, 0)).ok_or_else(damaged)?;
        let data = off.checked_add(len).and_then(|e| b.get(off..e)).ok_or_else(damaged)?;
        if off < end || off % 512 != 0 || len == 0 || len % 4 != 0 || Sha256::digest(data)[..] != h[16..48] || parts.iter().any(|p: &Part| p.kind == kind) {
            return Err(damaged());
        }
        end = off + len;
        parts.push(Part { kind, version: text(&h[48..72]), data });
    }
    let f = Firmware { version: text(&b[32..72]), parts };
    if f.part(Kind::Main).is_some() != f.part(Kind::Display).is_some() {
        return Err(damaged());
    }
    Ok(f)
}

#[cfg(test)]
#[allow(clippy::unwrap_used)]
pub(crate) mod tests {
    use super::*;

    /// A file with these parts, as tools/fw_file.py makes it.
    pub(crate) fn make(parts: &[(Kind, Vec<u8>, &str)]) -> Vec<u8> {
        let mut h = vec![0u8; HEAD];
        let mut body = Vec::new();
        h[..4].copy_from_slice(b"PAFW");
        h[4] = 1;
        h[12] = parts.len() as u8;
        h[16..16 + BOARD.len()].copy_from_slice(BOARD.as_bytes());
        h[32..37].copy_from_slice(b"1.2.3");
        for (i, (k, d, v)) in parts.iter().enumerate() {
            let at = 72 + 72 * i;
            for (o, x) in [*k as u32, (HEAD + body.len()) as u32, d.len() as u32, crc_words(d)].into_iter().enumerate() {
                h[at + 4 * o..at + 4 * o + 4].copy_from_slice(&x.to_le_bytes());
            }
            h[at + 16..at + 48].copy_from_slice(&Sha256::digest(d));
            h[at + 48..at + 48 + v.len()].copy_from_slice(v.as_bytes());
            body.extend_from_slice(d);
            body.resize(body.len().div_ceil(512) * 512, 0);
        }
        h[8..12].copy_from_slice(&((HEAD + body.len()) as u32).to_le_bytes());
        let c = crc_words(&h[..HEAD - 4]);
        h[HEAD - 4..].copy_from_slice(&c.to_le_bytes());
        h.extend_from_slice(&body);
        h
    }

    #[test]
    fn a_good_file_passes_and_every_wrong_bit_of_its_head_does_not() {
        let f = make(&[(Kind::Display, vec![1; 300], "1.2.3"), (Kind::Main, vec![2; 1000], "1.2.3"), (Kind::Loader, vec![3; 12], "2")]);
        let g = check(&f).unwrap();
        assert_eq!((g.version.as_str(), g.part(Kind::Main).unwrap().len(), g.parts[2].version.as_str()), ("1.2.3", 1000, "2"));
        for at in 0..HEAD * 8 {
            let mut b = f.clone();
            b[at / 8] ^= 1 << (at % 8);
            assert!(check(&b).is_err(), "bit {at}");
        }
        for at in [512, 811, 1024, 2023, 2048] {
            let mut b = f.clone();
            b[at] ^= 1;
            assert_eq!(check(&b).unwrap_err(), "File damaged.");
        }
        for n in [0, 3, 511, 512, 1000, f.len() - 1] {
            assert!(check(&f[..n]).is_err());
        }
        assert!(check(&make(&[(Kind::Main, vec![2; 8], "")])).is_err());
    }
}
