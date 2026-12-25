//! Two versions of one record over the same times: fair <old.bin> <new.bin>. Largest mean of 1, 8, 40, 400 points in each 50 ms, and noise at rest.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn read(a: &str) -> Vec<Point> {
    let d = std::fs::read(a).unwrap();
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); } }
    p.flush(&mut o);
    o
}
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (o, n) = (read(&a[1]), read(&a[2]));
    let len = [1usize, 8, 40, 400];
    let (mut w, mut b, mut top, mut segs) = ([0u32; 4], [0u32; 4], [[0f64; 4]; 2], 0);
    let mut rest: [Vec<f64>; 2] = [vec![], vec![]];
    for (x, y) in o.chunks(20_000).zip(n.chunks(20_000)) {
        let e = [x, y].map(|s| len.map(|l| s.chunks(l).filter_map(|c| { let k = c.iter().filter(|q| q.ok).count(); (2 * k > c.len()).then(|| (c.iter().filter(|q| q.ok).map(|q| q.amps).sum::<f64>() / k as f64).abs() * 1e6) }).fold(0.0, f64::max)));
        segs += 1;
        for k in 0..4 { w[k] += (e[1][k] > e[0][k] * 1.1 + 20.0) as u32; b[k] += (e[0][k] > e[1][k] * 1.1 + 20.0) as u32; for v in 0..2 { top[v][k] = top[v][k].max(e[v][k]); } }
        if e[0][1] < 30.0 && x.iter().all(|q| q.range == 0) {
            for (v, s) in [x, y].iter().enumerate() {
                let m: Vec<f64> = s.chunks(40).map(|c| c.iter().filter(|q| q.ok).map(|q| q.amps * 1e6).sum::<f64>() / c.iter().filter(|q| q.ok).count().max(1) as f64).collect();
                let a = m.iter().sum::<f64>() / m.len() as f64;
                rest[v].push((m.iter().map(|q| (q - a) * (q - a)).sum::<f64>() / m.len() as f64).sqrt());
            }
        }
    }
    let med = |v: &mut Vec<f64>| { v.sort_by(f64::total_cmp); v.get(v.len() / 2).copied().unwrap_or(f64::NAN) };
    println!("{} parts of 50 ms {segs}: worse {w:?} better {b:?} (1 sample, 20 us, 0.1 ms, 1 ms); largest old {:.0?} new {:.0?} uA; rest {} parts, 0.1 ms means sd {:.4} -> {:.4} uA", a[1].rsplit('/').next().unwrap(), top[0], top[1], rest[0].len(), med(&mut rest[0]), med(&mut rest[1]));
}
