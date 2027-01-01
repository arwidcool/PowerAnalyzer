//! A load that comes on inside a step of the set voltage, put into a record as the unit would read it: through the capacitor, the shunt and the loop,
//! into the current and into OUT+. What comes out of the normal view is with it less without it. vload <record.bin,..> <uA> <ms long> <ms behind the mark> [how: 1 normal, 2 load alone]
#[path = "vsteps.rs"] #[allow(dead_code)] mod vs;
use pa_dsp::{Pairer, Point};
use pa_proto::{Channel, Decoder, Frame};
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
    let a: Vec<String> = std::env::args().collect();
    let g = |i: usize| a[i].parse::<f64>().unwrap();
    let (ua, ms, at_ms) = (g(2), g(3), g(4));
    // SEEN: all that is drawn, not only what the load adds.
    let seen = std::env::var("SEEN").is_ok();
    let floor = std::env::var("FLOOR").map_or(0, |x| x.parse::<u8>().unwrap());
    let how: u8 = a.get(5).map_or(1, |x| x.parse().unwrap());
    // Loop in LOW and in MID, as in load.rs. 0.125 us steps, a value each point.
    let sim = |r: usize| -> Vec<(f64, f64)> {
        let [k, p, lag, zero, pole, shunt] = [[6.023, 41.07, 0.5648, 0.0617, 0.0067, 0.202], [293.94, 6.0393, 0.0086, 0.002, 0.0076, 0.00202]][r];
        let (mut v, mut lead, mut int, mut reg, mut slow) = (0.0f64, 0.0, 0.0, 0.0, 0.0);
        let h = 2.5e-3 / 20.0;
        (0..24_000).map(|j| {
            let load = if (j as f64) < ms * 400.0 { ua } else { 0.0 };
            for _ in 0..20 {
                let i = (reg - v) / shunt;
                let l = 0.0964 * (v - slow) / 0.3;
                slow += h * (v - slow) / 0.3;
                v += h * ((i - load) / 43.934 - l) / 1.0092;
                lead += h / pole * (v - lead);
                let y = lead + zero / pole * (v - lead);
                int -= h * k * y;
                reg += h / lag * (int - p * y - reg);
            }
            ((reg - v) / shunt, v)
        }).collect()
    };
    let add = [sim(0), sim(1)];
    for n in a[1].split(',') {
        let name = n.rsplit(['/', '\\']).next().unwrap();
        let d = std::fs::read(n).unwrap();
        let (m, t0) = vs::marks(&d);
        let run = |on: bool| -> Vec<Point> {
            let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], vec![]);
            p.plain = how == 0;
            p.alone((how == 2).then_some(0.0));
            let (mut range, mut by, mut was) = (0usize, vec![], (0.0, 0.0));
            // V a code, from the converter itself.
            let mut k = 0;
            for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
                let mut at = p.data_time(&f.hdr);
                by.clear(); by.extend_from_slice(f.codes);
                if on { for i in 0..f.hdr.count as usize {
                    at += pa_dsp::pair::pause_before(&f.hdr, f.flags, i);
                    while k + 1 < m.len() && m[k + 1].0 * 10 <= at { k += 1; }
                    let j = (at as i64 - (m[k].0 * 10) as i64) / 10 - (at_ms * 400.0) as i64;
                    let ch = Channel::from_flag(f.flags[i]);
                    match ch { Channel::Low => range = 0, Channel::Mid => range = 1, Channel::High => range = 2, _ => {} }
                    if range < 2 && j >= 0 && (j as usize) < 24_000 && !m[k].1 {
                        let (di, dv) = add[range][j as usize];
                        let w = match ch { Channel::Low => di * 102.02, Channel::Mid => di * 1.0202, Channel::Volt => (dv * 1e-3 + { let v = p.conv.volts(f.code(i)); echo(was.1, v) - echo(was.0, v) }) / ((p.conv.volts(40_000) - p.conv.volts(20_000)) / 20_000.0), _ => 0.0 };
                        let x = f.code(i) as f64 + w + ((at.wrapping_mul(2654435761) % 4096) as f64 / 4096.0) - 0.5;
                        if ch == Channel::Low || ch == Channel::Mid { was = (f.code(i) as f64, x); }
                        // At its lower end MID tells nothing and stays there with the load too, as the loop asks for far less; LOW comes off it. FLOOR=1: both come off, 2: none.
                        if w != 0.0 && (ch == Channel::Volt || floor == 1 || floor == 0 && ch == Channel::Low || f.code(i) >= 107) { by[2 * i..2 * i + 2].copy_from_slice(&(x.round().clamp(0.0, 65535.0) as u16).to_le_bytes()); }
                    }
                    at += 4;
                } }
                p.push_frame(&Frame { hdr: f.hdr, codes: &by, flags: f.flags, logic: f.logic }, &mut o);
                v.append(&mut o);
            } }
            p.flush(&mut o); v.append(&mut o); v
        };
        let (x, y) = std::thread::scope(|s| { let b = s.spawn(|| run(false)); let y = run(true); (b.join().unwrap(), y) });
        for (k, &(t, off)) in m.iter().enumerate() {
            if off || m.get(k + 1).is_some_and(|n| n.0 < t + 12_000) { continue; }
            let i = x.partition_point(|p| p.t < t);
            if i < 1200 || i + 16_000 > x.len() { continue; }
            let dv = (vs::level(&x[i + 12_000..i + 12_400], |p| p.volts) - vs::level(&x[i - 1000..i - 60], |p| p.volts)) * 1e3;
            let on = (at_ms * 400.0) as usize; let end = on + (ms * 400.0) as usize;
            let e = |a: usize, b: usize| x[i + a..i + b].iter().zip(&y[i + a..i + b]).filter(|(p, q)| p.ok && q.ok && p.range < 2).fold((f64::MAX, f64::MIN, 0.0), |z, (p, q)| { let w = (q.amps - if seen { 0.0 } else { p.amps }) * 1e6; (z.0.min(w), z.1.max(w), z.2 + w * 2.5e-3) });
            let (b, w, h) = (e(on.saturating_sub(400), on), e(on, end), e(end, end + 2000));
            println!("{} {:.4} {:+.1} mV {}: before {:.0} {:+.0}; on {:.0} {:+.0}; behind {:.0} {:+.0} uA; charge {:.1} of {:.1} nC", &name[..name.len().min(9)], (t - t0) as f64 / 4e5, dv, ["L", "M", "H"][x[i + on].range as usize], b.0, b.1, w.0, w.1, h.0, h.1, b.2 + w.2 + h.2, ua * ms);
        }
    }
}
