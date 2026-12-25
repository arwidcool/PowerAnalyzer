//! The header lines of a recording, written again in place once it has stopped. The samples behind them never move.
use std::fs::OpenOptions;
use std::io::{Error, ErrorKind, Read, Seek, SeekFrom, Write};
use std::path::Path;

/// Raw samples, or means of blocks (ui/src/state/rowfile.ts).
const MAGIC: [&[u8]; 2] = [b"PACAP1\n", b"PACAV1\n"];

/// Two lines, nothing behind them.
fn whole(h: &[u8]) -> bool {
    MAGIC.iter().any(|m| h.starts_with(m)) && h.ends_with(b"\n") && h.iter().filter(|b| **b == b'\n').count() == 2
}

/// Replaces the header of `path` by `header`. Refused unless the old one is exactly as long.
pub fn rewrite(path: &Path, header: &[u8]) -> std::io::Result<()> {
    let bad = |t: &str| Err(Error::new(ErrorKind::InvalidData, t));
    if !whole(header) {
        return bad("bad header");
    }
    let mut f = OpenOptions::new().read(true).write(true).open(path)?;
    let mut old = vec![0u8; header.len()];
    f.read_exact(&mut old)?;
    if !whole(&old) || old[..7] != header[..7] {
        return bad("the header has another length");
    }
    f.seek(SeekFrom::Start(0))?;
    f.write_all(header)?;
    f.sync_all()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn file(name: &str, b: &[u8]) -> std::path::PathBuf {
        let p = std::env::temp_dir().join(format!("pa-rechead-{}-{name}", std::process::id()));
        std::fs::write(&p, b).unwrap();
        p
    }

    #[test]
    fn same_length_is_replaced_and_the_samples_stay() {
        let body: Vec<u8> = (0..=255u8).cycle().take(5000).collect();
        let p = file("a", &[b"PACAP1\n{\"a\":1}      \n".as_slice(), &body].concat());
        rewrite(&p, b"PACAP1\n{\"a\":1,\"b\":2}\n").unwrap();
        assert_eq!(std::fs::read(&p).unwrap(), [b"PACAP1\n{\"a\":1,\"b\":2}\n".as_slice(), &body].concat());
        std::fs::remove_file(p).unwrap();
    }

    #[test]
    fn another_length_or_a_broken_header_changes_nothing() {
        let was = b"PACAP1\n{\"a\":1}\nPAS1\n\n\x00\x01xxxxxxxxxxxxxxxxxxxx".as_slice();
        let p = file("b", was);
        assert!(rewrite(&p, b"PACAP1\n{\"a\":1  }\n").is_err());
        assert!(rewrite(&p, b"PACAP1\n{}\n").is_err());
        // means never become samples
        assert!(rewrite(&p, b"PACAV1\n{\"a\":1}\n").is_err());
        assert!(rewrite(&p, b"PACAP1\n{\"a\":1}").is_err());
        assert_eq!(std::fs::read(&p).unwrap(), was);
        std::fs::remove_file(p).unwrap();
    }
}
