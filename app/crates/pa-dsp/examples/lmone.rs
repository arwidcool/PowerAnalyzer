//! Single samples at the LOW and MID changes: per point behind the change the lowest, 10 %, middle, 90 %, highest, uA, and the worst ones. lmone <raw.bin>
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn main() {
    let d = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new());
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } } p.flush(&mut o); v.append(&mut o);
    for (what, a, b) in [("LOW to MID", 0u8, 1u8), ("MID to LOW", 1, 0)] {
        let ks: Vec<usize> = (400..v.len().saturating_sub(700)).filter(|&k| v[k - 1].range == a && v[k].range == b && v[k].volts > 3.0).collect(); println!("{what} {}", ks.len()); if ks.is_empty() { continue; }
        let off: Vec<i32> = (-60..0).step_by(6).chain(-6..14).chain((14..60).step_by(4)).chain((60..340).step_by(12)).collect();
        for w in off.windows(2) { let mut x: Vec<f64> = ks.iter().flat_map(|&k| (w[0]..w[1]).map(move |t| (k as i32 + t) as usize)).filter(|&i| v[i].ok).map(|i| v[i].amps * 1e6).collect(); if x.is_empty() { continue; } x.sort_by(f64::total_cmp); let q = |f: f64| x[((x.len() - 1) as f64 * f) as usize]; println!("{:5} {:7.0} {:7.0} {:7.0} {:7.0} {:7.0}", w[0], x[0], q(0.1), q(0.5), q(0.9), q(1.0)); }
        let mut ext: Vec<(i32, f64)> = ks.iter().map(|&k| (-60..340).map(|t| (t, v[(k as i32 + t) as usize].amps * 1e6)).fold((0, 0.0f64), |m, x| if x.1.abs() > m.1.abs() { x } else { m })).collect(); ext.sort_by(|a, b| b.1.abs().total_cmp(&a.1.abs())); println!("largest of each change: median {:.0}, 90 % {:.0}; worst {:?}", ext[ext.len() / 2].1.abs(), ext[ext.len() / 10].1.abs(), ext.iter().take(12).map(|e| (e.0, e.1.round())).collect::<Vec<_>>());
    }
}
