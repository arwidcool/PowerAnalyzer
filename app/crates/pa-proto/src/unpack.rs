//! Packed frames ("PAZ1") back to plain PAS1 frames, exact to the bit. Layout: firmware src/net/Pack.h, same as ui/src/link/unpack.ts.
//! Port 5026 sends them to a reader that asks with `ASK`; older firmware ignores it and stays plain.

use crate::{HDR_BYTES, MAGIC, MAX_FRAME_BYTES};

pub const MAGIC_PACKED: u32 = 0x315A_4150;
/// Sent once after connecting.
pub const ASK: &[u8] = b"PACK\n";
const LAG_MARKS: usize = 25;

fn u16le(b: &[u8], o: usize) -> usize {
    u16::from_le_bytes([b[o], b[o + 1]]) as usize
}
fn u32le(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]])
}

/// Any chunk in, plain bytes out. What is no whole packed frame goes on as it is: the decoder finds its way.
#[derive(Default)]
pub struct Unpacker {
    buf: Vec<u8>,
}

impl Unpacker {
    pub fn feed(&mut self, data: &[u8], out: &mut Vec<u8>) {
        self.buf.extend_from_slice(data);
        let mut at = 0;
        while at < self.buf.len() {
            let b = &self.buf[at..];
            let k = b.len().min(4);
            if b[..k] != MAGIC.to_le_bytes()[..k] && b[..k] != MAGIC_PACKED.to_le_bytes()[..k] {
                out.push(b[0]);
                at += 1;
                continue;
            }
            if b.len() < HDR_BYTES {
                break;
            }
            let (magic, fb) = (u32le(b, 0), u32le(b, 8) as usize);
            if !(HDR_BYTES..=MAX_FRAME_BYTES).contains(&fb) {
                out.push(b[0]);
                at += 1;
                continue;
            }
            if b.len() < fb {
                break;
            }
            if magic == MAGIC || frame(&b[..fb], out).is_none() {
                out.extend_from_slice(&b[..fb]);
            }
            at += fb;
        }
        self.buf.drain(..at);
    }
}

/// None: damaged, `out` as before.
fn frame(b: &[u8], out: &mut Vec<u8>) -> Option<()> {
    let (hb, n) = (u16le(b, 6), u16le(b, 24));
    let lines = if b[27] != 0 { n / 2 } else { 0 };
    if hb < HDR_BYTES || hb > b.len() || n % 128 != 0 {
        return None;
    }
    let (q, size) = (out.len(), hb + 3 * n + lines);
    out.extend_from_slice(&b[..hb]);
    out.resize(q + size, 0);
    let o = &mut out[q..];
    o[0..4].copy_from_slice(&MAGIC.to_le_bytes());
    o[8..12].copy_from_slice(&(size as u32).to_le_bytes());
    o[52..56].copy_from_slice(&(hb as u32).to_le_bytes());
    o[56..60].copy_from_slice(&((hb + 2 * n) as u32).to_le_bytes());
    let (codes, rest) = o[hb..].split_at_mut(2 * n);
    let (marks, tail) = rest.split_at_mut(n);
    let done = (|| {
        let r = words(b, u32le(b, 56) as usize, marks, LAG_MARKS)?;
        if lines != 0 {
            words(b, r, tail, 1)?;
        }
        let (mut r, mut was) = (u32le(b, 52) as usize, [0u16; 8]);
        for k in (0..n).step_by(16) {
            let ws = *b.get(r)?;
            r += 1;
            for h in 0..2 {
                let s = (ws >> (4 * h)) & 15;
                let w = if s == 15 { 16 } else { s as u32 };
                let (mut acc, mut bits) = (0u32, 0u32);
                for i in k + 8 * h..k + 8 * h + 8 {
                    while bits < w {
                        acc |= (*b.get(r)? as u32) << bits;
                        r += 1;
                        bits += 8;
                    }
                    let z = acc & ((1u32 << w) - 1);
                    acc >>= w;
                    bits -= w;
                    let c = &mut was[(marks[i] & 7) as usize];
                    *c = c.wrapping_add(((z >> 1) ^ (z & 1).wrapping_neg()) as u16);
                    codes[2 * i..2 * i + 2].copy_from_slice(&c.to_le_bytes());
                }
            }
        }
        Some(())
    })();
    if done.is_none() {
        out.truncate(q);
    }
    done
}

/// 32 words at a time: a bit for each that differs from the one `lag` before it, then those. Gives where it ended.
fn words(b: &[u8], mut r: usize, to: &mut [u8], lag: usize) -> Option<usize> {
    for k in (0..to.len() / 4).step_by(32) {
        let m = u32le(b.get(r..r + 4)?, 0);
        r += 4;
        for j in 0..32 {
            let i = k + j;
            let x = if m >> j & 1 != 0 {
                r += 4;
                u32le(b.get(r - 4..r)?, 0)
            } else if i >= lag {
                u32le(to, 4 * (i - lag))
            } else {
                0
            };
            to.get_mut(4 * i..4 * i + 4)?.copy_from_slice(&x.to_le_bytes());
        }
    }
    Some(r)
}
