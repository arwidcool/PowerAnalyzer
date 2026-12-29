//! A load that comes on inside the correction must come out whole: `mA` more in MID from 10 to 40 and 200 to 300 points behind each LOW to MID, and
//! `uA` more in LOW from 40 to 140 points behind each MID to LOW. lmwhole <raw.bin> <mA> <uA> [echo: the higher code also lifts the reading of OUT+ behind it, as the ADC does]
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, Frame};
const ZERO: f64 = 7745.0;
const CODE: f64 = 102.02;
const ECHO_FROM: f64 = -80.0;
const ECHO_STEP: f64 = 20.0;
/// Under it nothing was measured. The lowest step starts at 1 V.
const ECHO_LEAST: f64 = 0.5;
const ECHO_V: [f64; 9] = [1.0, 2.0, 3.3, 4.0, 5.0, 8.0, 10.0, 12.0, 14.8];
#[rustfmt::skip]
const ECHO: [[f64; 33]; 9] = [
    [0.16, 0.02, -0.94, -1.12, -1.30, -0.53, 0.68, 1.36, 2.26, 3.12, 3.85, 4.36, 4.68, 5.08, 5.35, 5.53, 5.67, 5.74, 5.73, 5.61, 5.43, 5.21, 5.03, 4.96, 5.05, 5.36, 5.87, 6.53, 7.28, 8.11, 9.00, 9.94, 10.90],
    [0.81, -0.23, -0.97, -1.97, -2.79, -2.13, -0.73, -0.17, 1.04, 2.21, 3.23, 4.05, 4.68, 5.08, 5.35, 5.53, 5.67, 5.74, 5.73, 5.61, 5.43, 5.21, 5.03, 4.96, 5.05, 5.36, 5.87, 6.53, 7.28, 8.11, 9.00, 9.94, 10.90],
    [1.07, 0.86, 0.58, 0.30, 0.03, 0.37, 0.74, 0.95, 1.30, 2.22, 3.14, 3.88, 4.62, 5.18, 5.56, 5.95, 6.10, 6.12, 6.08, 5.88, 5.66, 5.40, 5.10, 4.75, 4.20, 4.70, 5.50, 5.84, 6.46, 7.14, 7.83, 8.41, 8.93],
    [0.49, 0.43, 0.29, 0.16, -0.01, -0.08, -0.22, -0.31, -0.20, 0.24, 0.92, 1.68, 2.31, 2.86, 3.34, 3.71, 3.91, 3.96, 3.92, 3.79, 3.58, 3.32, 3.08, 2.90, 2.93, 3.26, 3.80, 4.49, 5.25, 6.02, 6.76, 7.48, 8.21],
    [-0.35, -0.18, -0.12, -0.05, -0.04, -0.00, -0.07, 0.01, -0.25, 0.23, 0.38, 0.80, 1.27, 1.79, 2.33, 2.78, 3.08, 3.23, 3.28, 3.21, 3.03, 2.81, 2.67, 2.62, 2.76, 3.17, 3.79, 4.54, 5.39, 6.27, 7.17, 8.06, 8.96],
    [-0.84, -0.75, -0.68, -0.36, -0.17, -0.06, 0.03, 0.07, 0.27, 0.43, 0.47, 0.54, 0.59, 0.62, 0.63, 0.68, 0.72, 0.84, 1.01, 1.10, 1.10, 1.09, 1.17, 1.37, 1.81, 2.57, 3.66, 5.01, 6.41, 7.76, 9.07, 10.34, 11.62],
    [-1.21, -1.17, -0.56, -0.41, -0.04, -0.24, -0.11, -0.01, 0.29, 0.39, 0.48, 0.66, 0.88, 1.06, 1.18, 1.31, 1.45, 1.62, 1.80, 1.92, 1.92, 1.87, 1.89, 2.13, 2.81, 3.41, 3.84, 4.55, 5.33, 6.06, 6.70, 7.25, 7.82],
    [-1.75, -1.36, -0.63, -0.31, -0.05, 0.01, 0.02, 0.07, 0.38, 0.46, 0.61, 0.87, 1.21, 1.50, 1.69, 1.95, 2.18, 2.41, 2.59, 2.73, 2.73, 2.65, 2.60, 2.89, 3.82, 4.24, 4.02, 4.09, 4.24, 4.37, 4.32, 4.16, 4.03],
    [0.13, -0.41, -0.34, -0.34, -0.29, -0.03, 0.37, 0.58, 0.94, 1.18, 1.30, 1.43, 1.65, 1.82, 1.88, 1.95, 2.18, 2.41, 2.59, 2.73, 2.73, 2.65, 2.60, 2.89, 3.82, 4.24, 4.02, 4.09, 4.24, 4.37, 4.32, 4.16, 4.03],
];

/// V to take off a reading of `v` behind the current `code`, for the slope of OUT+.
pub fn echo(code: f64, v: f64) -> f64 {
    if v < ECHO_LEAST {
        return 0.0;
    }
    let x = (((code - ZERO) / CODE - ECHO_FROM) / ECHO_STEP).clamp(0.0, 31.999);
    let k = x as usize;
    let j = ECHO_V.partition_point(|a| *a <= v).clamp(1, ECHO_V.len() - 1) - 1;
    let u = ((v - ECHO_V[j]) / (ECHO_V[j + 1] - ECHO_V[j])).clamp(0.0, 1.0);
    let at = |r: &[f64; 33]| r[k] + (r[k + 1] - r[k]) * (x - k as f64);
    (at(&ECHO[j]) * (1.0 - u) + at(&ECHO[j + 1]) * u) * 1e-3
}

fn main() {
    let a: Vec<String> = std::env::args().collect(); let d = std::fs::read(&a[1]).unwrap(); let (ma, ua): (f64, f64) = (a[2].parse().unwrap(), a[3].parse().unwrap());
    // 40 V/A in MID, 4000 in LOW. The time since the change counts in samples of the current.
    let (km, kl) = ((ma * 1e-3 * 40.0 / 2.5 * 65536.0).round() as u32, (ua * 1e-6 * 4000.0 / 2.5 * 65536.0).round() as u32);
    let run = |on: bool| -> (Vec<Point>, Vec<(u64, u8)>) {
        let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new()); let lift = a.len() > 4; let (mut was, mut n, mut seen) = (9u8, 0u32, (0.0, 0.0)); let mut marks = vec![];
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
            let per = if f.hdr.sps == 1_000_000 { 2 } else { 1 };
            let codes: Vec<u16> = (0..f.hdr.count as usize).map(|i| { let c = f.code(i); let ch = f.flags[i] & 7; if ch == 3 && on && lift { let x = p.conv.volts(c); let k = (p.conv.volts(40_000) - p.conv.volts(20_000)) / 20_000.0; let d = echo(seen.1, x) - echo(seen.0, x); return (c as f64 + d / k).round() as u16; } if ch > 1 { if ch == 2 { was = 2; } return c; } seen = (c as f64, c as f64); if ch != was { was = ch; n = 0; } n += 1; let k = n / per;
                if on && c >= 107 && c < 60000 { if ch == 1 && ((10..40).contains(&k) || (200..300).contains(&k)) { seen.1 = (c as u32 + km).min(65000) as f64; return seen.1 as u16; } if ch == 0 && (40..140).contains(&k) { seen.1 = (c as u32 + kl).min(65000) as f64; return seen.1 as u16; } } c }).collect();
            let by: Vec<u8> = codes.iter().flat_map(|c| c.to_le_bytes()).collect(); marks.push((0, 0));
            p.push_frame(&Frame { hdr: f.hdr, codes: &by, flags: f.flags, logic: f.logic }, &mut o); v.append(&mut o);
        } }
        p.flush(&mut o); v.append(&mut o); (v, marks)
    };
    let (x, y) = (run(false).0, run(true).0); assert_eq!(x.len(), y.len());
    for (r, want, from, to) in [(1u8, ma * 1e-3, 18, 38), (1, ma * 1e-3, 212, 290), (0, ua * 1e-6, 46, 130)] {
        let (mut last, mut n, mut all) = (0usize, 0, vec![]);
        for k in 1..x.len() { if x[k].range == r && x[k - 1].range != r && x[k - 1].range < 2 { last = k; n += 1; }
            if last > 0 && x[k].range == r && (from..to).contains(&(k - last)) && x[k].volts > 3.0 && x[k..].iter().take(20).all(|q| q.range == r) { all.push((y[k].amps - x[k].amps) / want * 100.0); } }
        if all.is_empty() { continue; } all.sort_by(f64::total_cmp); let q = |f: f64| all[((all.len() - 1) as f64 * f) as usize];
        println!("{} {}: {n} changes, {} samples; of the load came out: 1 % {:.2} %, 10 % {:.2}, half {:.2}, 90 % {:.2}, 99 % {:.2}", a[1].rsplit('/').next().unwrap(), if r == 1 { "MID" } else { "LOW" }, all.len(), q(0.01), q(0.1), q(0.5), q(0.9), q(0.99));
    }
}
