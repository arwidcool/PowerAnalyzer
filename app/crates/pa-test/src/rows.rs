//! A recording of means (ui/src/state/rowfile.ts): behind the two text lines 88 bytes per block, little endian. No raw
//! samples. Mean times samples is the exact sum, and every sample without a value is counted by kind, so charge and
//! energy are those of the raw samples.

use crate::limits::Item;
use crate::source::About;
use pa_dsp::pair::Cause;
use pa_dsp::Block;
use serde_json::Value;
use std::io::Read;

/// First line of the file.
pub const MAGIC: &str = "PACAV1\n";
const SIZE: usize = 88;

fn block(b: &[u8]) -> Block {
    let d = |o: usize| f64::from_le_bytes(b[o..o + 8].try_into().unwrap_or_default());
    let f = |o: usize| f32::from_le_bytes(b[o..o + 4].try_into().unwrap_or_default()) as f64;
    let n = |o: usize| u16::from_le_bytes([b[o], b[o + 1]]) as u32;
    let (ok, gaps, lost, skipped, unmeasured) = (n(56), n(58) | n(84) << 16, n(60) | n(86) << 16, n(62), n(64));
    let cause = if lost > 0 { Some(Cause::Lost) } else if unmeasured > 0 { Some(Cause::Unmeasured) } else if skipped > 0 { Some(Cause::Skipped) } else { None };
    Block { t: d(0).max(0.0) as u64, amps: d(8), volts: d(16), watts: d(24), amps_min: f(32), amps_max: f(36), volts_min: f(40), volts_max: f(44), watts_min: f(48), watts_max: f(52),
        ok, gaps, lost, skipped, unmeasured, fill_a: d(68), fill_w: d(76), cause, n: lost.saturating_add(ok + skipped + unmeasured).max(1), range: b[66].min(2), v_only: if b[67] == 1 { gaps } else { 0 }, more: 0 }
}

/// Every block after the header. One cut off by a crash is left out.
pub fn read(name: &str, header: Value, r: &mut dyn Read, f: &mut dyn FnMut(Item)) -> Result<About, String> {
    let every = header["rows"]["every"].as_u64().filter(|e| *e > 0).ok_or_else(|| format!("{name}: the header is damaged."))?;
    let (mut buf, mut have, mut first, mut was) = (vec![0u8; SIZE * 1024], 0, None, 0u64);
    loop {
        let n = r.read(&mut buf[have..]).map_err(|e| format!("{name}: {e}"))?;
        have += n;
        let whole = have / SIZE * SIZE;
        for b in buf[..whole].chunks_exact(SIZE) {
            let mut b = block(b);
            b.t -= *first.get_or_insert(b.t);
            // A hole of 3 h and longer: the time since the block before tells its length.
            if b.lost == u32::MAX {
                b.more = b.t.saturating_sub(was + every).saturating_sub(u64::from(u32::MAX));
            }
            was = b.t;
            f(Item::Block(&b));
        }
        buf.copy_within(whole..have, 0);
        have -= whole;
        if n == 0 {
            break;
        }
    }
    let c = |i: usize| header["rows"]["counters"][i].as_u64().unwrap_or(0);
    let (corrected, broken) = (header["rows"]["corrected"].as_bool(), c(3) + c(6));
    Ok(About { header, corrected, broken })
}

#[cfg(test)]
mod tests {
    use super::*;

    /// 3 s without samples in one block: the count goes over 16 bits.
    #[test]
    fn a_long_hole_keeps_its_number_of_lost_samples() {
        let mut b = [0u8; SIZE];
        for (o, x) in [(56usize, 300u32), (58, 1_200_100), (60, 1_200_100)] {
            b[o..o + 2].copy_from_slice(&(x as u16).to_le_bytes());
        }
        b[84..86].copy_from_slice(&((1_200_100u32 >> 16) as u16).to_le_bytes());
        b[86..88].copy_from_slice(&((1_200_100u32 >> 16) as u16).to_le_bytes());
        let b = block(&b);
        assert_eq!((b.ok, b.gaps, b.lost), (300, 1_200_100, 1_200_100));
    }
}
