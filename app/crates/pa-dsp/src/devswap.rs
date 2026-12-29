//! What a unit took off the codes at the changes between LOW and MID (header `lag` `LAG_SWAPPED`), from its notes.
//!
//! The unit does it in integers (firmware board/SwapLogic.h). The same steps are here, so the code as measured comes back to
//! the bit: `add_back`. The shapes are the ones of swap.rs and lift.rs.

use crate::lift::{BY, ON};
use crate::swap::{HUMPS, SHARE, SWINGS, SWINGS_NONE, UPS, UPS_NONE};
use pa_proto::{Frame, NOTE_BYTES};

pub const KIND_UP: u8 = 0;
pub const KIND_BACK: u8 = 1;
pub const KIND_LIFT: u8 = 2;
pub const KIND_HUMP: u8 = 3;
/// `again`: none.
pub const NEVER: u16 = 0xFFFF;
/// Codes under this say only "at the end of the range": never changed, never made.
const FLOOR: u16 = 107;

/// One thing taken off. See `Note` in board/SwapLogic.h for the fields.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Note {
    pub kind: u8,
    pub ph: u8,
    pub off: i8,
    /// us of pauses from `at` to the frame's first sample, when `at` is before it.
    pub paused: u8,
    /// First sample of its window, from the frame's first.
    pub at: i16,
    pub len: u16,
    pub amps: i16,
    /// mV.
    pub volts: u16,
    pub began: i16,
    pub again: u16,
    pub scale: u16,
    /// Good samples at MID's edge the unit left as measured, a bit each in their order.
    pub left: u16,
}

pub fn notes(f: &[u8]) -> impl Iterator<Item = Note> + '_ {
    f.chunks_exact(NOTE_BYTES).map(|b| {
        let w = |k: usize| u16::from_le_bytes([b[4 + 2 * k], b[5 + 2 * k]]);
        Note { kind: b[0], ph: b[1], off: b[2] as i8, paused: b[3], at: w(0) as i16, len: w(1), amps: w(2) as i16, volts: w(3), began: w(4) as i16, again: w(5), scale: w(6), left: w(7) }
    })
}

/// us a sample's flags say the clock ran on before it.
fn ran(f: u8) -> i32 {
    (((f >> 5) & 6) | ((f >> 3) & 1)) as i32
}

fn point_of(us: i32, ph: u8) -> i32 {
    (4 * us + ph as i32).div_euclid(10)
}

/// The last row at or under x, len - 2 at most, and how far to the next, 1/16384, 0 at least.
fn place(row: &[i32], x: i32) -> (usize, i32) {
    let k = (0..row.len() - 1).take_while(|&k| k == 0 || row[k] <= x).last().unwrap_or(0);
    let d = x - row[k];
    (k, if d > 0 { (((d as i64) << 14) / (row[k + 1] - row[k]) as i64) as i32 } else { 0 })
}

/// Up to four rows with their weights, 1/16384.
struct Mix {
    rows: [Vec<i32>; 4],
    w: [i32; 4],
}

impl Mix {
    fn row<const N: usize>(r: &[f64; N]) -> Vec<i32> {
        r.iter().map(|&x| x.round() as i32).collect()
    }
    /// uA x 64 at index x / den, 0 behind the rows.
    fn value(&self, x: u32, den: u32) -> i32 {
        let len = self.rows[0].len() as u32;
        if x > (len - 1) * den {
            return 0;
        }
        let k = (x / den).min(len - 2);
        let z = x - k * den;
        let at = |k: u32| (0..4).filter(|&i| self.w[i] != 0).map(|i| self.w[i] * self.rows[i][k as usize]).sum::<i32>();
        let s = (at(k) >> 4) as i64 * (den - z) as i32 as i64 + (at(k + 1) >> 4) as i64 * z as i32 as i64;
        (((s >> 4) as i32 as i64 * (65536 / den) as i64) >> 16) as i32
    }
}

const LOADS: [i32; 5] = [200, 250, 310, 400, 520];
const TALL_AT: [i32; 3] = [3300, 4000, 5000];
const UP_TALL: [i32; 3] = [16187, 16531, 16990];
const SWING_TALL: [i32; 3] = [15270, 16433, 18383];
const VOLTS: [i32; 6] = [3300, 4000, 5000, 8000, 12000, 15000];

fn mix_up(amps16: i32, mv: i32, swing: bool) -> Mix {
    let low = amps16.max(150 * 16);
    let (i, u) = if amps16 < LOADS[0] * 16 {
        (0, (low - LOADS[0] * 16) * 16384 / ((LOADS[1] - LOADS[0]) * 16))
    } else {
        let (i, u) = place(&LOADS.map(|l| l * 16), low);
        (i, u.min(21299))
    };
    let (j, w) = place(&TALL_AT, mv);
    let w = w.min(16384) as i64;
    let tall = if swing { &SWING_TALL } else { &UP_TALL };
    let tallf = ((tall[j] as i64 * (16384 - w) + tall[j + 1] as i64 * w) >> 14) as i32;
    let (n, v) = place(&VOLTS, mv);
    let v = v.min(16384) as i64;
    let share = if amps16 >= 150 * 16 { 16384 } else { (amps16.max(0)) * 16384 / (150 * 16) };
    let tallf = (tallf as i64 * share as i64) >> 14;
    let none = 16384 - share as i64;
    let rows = if swing {
        [Mix::row(&SWINGS[i]), Mix::row(&SWINGS[i + 1]), Mix::row(&SWINGS_NONE[n]), Mix::row(&SWINGS_NONE[n + 1])]
    } else {
        [Mix::row(&UPS[i]), Mix::row(&UPS[i + 1]), Mix::row(&UPS_NONE[n]), Mix::row(&UPS_NONE[n + 1])]
    };
    let w = [(((16384 - u) as i64 * tallf) >> 14) as i32, ((u as i64 * tallf) >> 14) as i32, (((16384 - v) * none) >> 14) as i32, ((v * none) >> 14) as i32];
    Mix { rows, w }
}

fn up_at(m: &Mix, us: i32) -> i32 {
    if us < 0 {
        return 0;
    }
    m.value(if us < 60 { us as u32 * 5 } else { 300 + (us - 60) as u32 }, 5)
}

fn swing_at(m: &Mix, q: i32) -> i32 {
    let x = if q < 160 { q * 10 } else { 1600 + (q - 160) };
    m.value(x.max(0) as u32, 40)
}

fn back_at(amps16: i32, k: i32) -> i32 {
    let (i, u) = place(&[90, 140, 180], amps16 >> 4);
    let u = u.min(16384);
    let q = (k / 4).min(39) as usize;
    let s = |i: usize| (SHARE[i][q] * 1000.0).round() as i32;
    let share = (s(i) * (16384 - u) + s(i + 1) * u) >> 14;
    ((amps16 as i64 * share as i64 * 4) / 1000) as i32
}

fn lift_row(level16: i32, mv: i32) -> [i32; 55] {
    let (i, u) = place(&[1000, 4000, 8000, 12000, 15000], mv);
    let u = u.min(16384);
    let m = |t: &[[f64; 55]; 5], i: usize, k: usize| (t[i][k] * 1000.0).round() as i32;
    std::array::from_fn(|k| {
        let row = |i: usize| m(&BY, i, k) * level16 / 250 + m(&ON, i, k) * 64;
        let (a, b) = (row(i), row(i + 1));
        a + (((b - a) as i64 * u as i64) >> 14) as i32
    })
}

fn lift_at(row: &[i32; 55], x4: i32) -> i32 {
    if x4 < 0 {
        return 0;
    }
    if x4 >= 54 * 4 {
        return row[54];
    }
    let k = (x4 >> 2) as usize;
    (row[k] * (4 - (x4 & 3)) + row[k + 1] * (x4 & 3)) >> 2
}

fn mix_hump(mv: i32) -> Mix {
    let (n, v) = place(&VOLTS, mv);
    let v = v.min(16384);
    Mix { rows: [Mix::row(&HUMPS[n]), Mix::row(&HUMPS[n + 1]), vec![0; 90], vec![0; 90]], w: [16384 - v, v, 0, 0] }
}

fn hump_at(m: &Mix, q: i32) -> i32 {
    let q = q + 80;
    let x = if q < 320 { q * 10 } else { 3200 + (q - 320) };
    if q < 0 || x >= 89 * 40 {
        0
    } else {
        m.value(x as u32, 40)
    }
}

fn codes(ua64: i32, scale: u16, kind: u8) -> i32 {
    let sh = if kind == KIND_BACK { 14 } else { 20 };
    ((ua64 as i64 * scale as i64 + (1i64 << (sh - 1))) >> sh) as i32
}

enum Made {
    Up(Mix, Mix),
    Back,
    Lift([i32; 55]),
    Hump(Mix),
}

/// The codes as measured, from a frame's codes and notes.
pub fn add_back(f: &Frame<'_>) -> Vec<u8> {
    let mut out: Vec<u16> = (0..f.hdr.count as usize).map(|k| f.code(k)).collect();
    walk(f, |k, codes, left| {
        if !left && out[k] >= FLOOR {
            out[k] = (out[k] as i32 + codes) as u16;
        }
    });
    out.iter().flat_map(|c| c.to_le_bytes()).collect()
}

/// The samples at MID's edge the unit left as measured, since they would have left the range: the sample and the codes it kept.
pub fn owed(f: &Frame<'_>) -> Vec<(usize, i32)> {
    let mut v = Vec::new();
    walk(f, |k, codes, left| {
        if left {
            v.push((k, codes));
        }
    });
    v
}

/// Every sample of the notes in this frame: its place, the codes of the shape there, and whether the unit left them on.
fn walk(f: &Frame<'_>, mut each: impl FnMut(usize, i32, bool)) {
    let n = f.hdr.count as usize;
    for note in notes(f.notes) {
        let (a, mv) = (note.amps as i32, note.volts as i32);
        let made = match note.kind {
            KIND_UP => Made::Up(mix_up(a, mv, false), mix_up(a, mv, true)),
            KIND_BACK => Made::Back,
            KIND_LIFT => Made::Lift(lift_row(a, mv)),
            KIND_HUMP => Made::Hump(mix_hump(mv)),
            _ => continue,
        };
        let at = note.at as i32;
        let from = at.max(0) as usize;
        let to = (at + note.len as i32).clamp(0, n as i32) as usize;
        if from >= to {
            continue;
        }
        // us of the first sample looked at, from `at`.
        let mut us = if at < 0 { -at + note.paused as i32 } else { 0 };
        let chan = if note.kind == KIND_BACK { 0 } else { 1 };
        let mut edge = 0u32;
        for k in from..to {
            let fl = f.flags[k];
            if k > from {
                us += 1 + ran(fl);
            }
            if fl & 7 != chan || fl & 0x30 != 0 {
                continue;
            }
            let mut left = false;
            if note.kind == KIND_UP && note.again != NEVER {
                let (p, q) = (point_of(us, note.ph), 4 * note.again as i32 + note.ph as i32);
                if p >= (q - 4).div_euclid(10) && p < (q + 12 + 9).div_euclid(10) {
                    edge += 1;
                    left = edge <= 16 && note.left >> (edge - 1) & 1 != 0;
                }
            }
            let v = match &made {
                Made::Up(up, swing) => {
                    if note.again != NEVER && us >= note.again as i32 {
                        swing_at(swing, 4 * (us - note.again as i32) + note.off as i32)
                    } else {
                        up_at(up, us - note.began as i32)
                    }
                }
                Made::Back => back_at(a, point_of(us, note.ph)),
                Made::Lift(row) => {
                    let p = point_of(us, note.ph);
                    if (0..55).contains(&p) { lift_at(row, 4 * p - note.off as i32) } else { 0 }
                }
                Made::Hump(m) => hump_at(m, 4 * us - note.began as i32),
            };
            each(k, codes(v, note.scale, note.kind), left);
        }
    }
}
