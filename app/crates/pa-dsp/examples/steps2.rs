//! Voltage steps of a whole record with nothing connected: steps2 <raw.bin> <raw.bin.ev>. .ev lines: seconds, byte offset, from V, to V.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn worst(p: &[Point], n: usize) -> f64 {
    p.chunks(n).filter_map(|c| {
        let v: Vec<f64> = c.iter().filter(|q| q.ok).map(|q| q.amps).collect();
        (v.len() * 2 > c.len()).then(|| (v.iter().sum::<f64>() / v.len() as f64).abs())
    }).fold(0.0, f64::max) * 1e6
}
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o, mut at, mut ends) = (Decoder::new(), Pairer::default(), Vec::<Point>::new(), Vec::new(), vec![0usize]);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() { ends.push(ends[ends.len() - 1] + f.hdr.frame_bytes as usize); p.push_frame(&f, &mut o); at.push(o.len()); }
    }
    p.flush(&mut o);
    let ev: Vec<(usize, f64, f64)> = std::fs::read_to_string(&a[2]).unwrap().lines().map(|l| { let w: Vec<f64> = l.split_whitespace().map(|x| x.parse().unwrap()).collect(); (ends.partition_point(|e| *e <= w[1] as usize) - 1, w[2], w[3]) }).collect();
    for (k, e) in ev.iter().enumerate() {
        let i = at[e.0.min(at.len() - 1)];
        let j = ev.get(k + 1).map_or(o.len(), |n| at[n.0.min(at.len() - 1)]).saturating_sub(4000).max(i);
        let mv = &o[i..j];
        let r = &mv[mv.len() / 2..]; // at rest
        let (m, n) = (r.iter().filter(|q| q.ok).map(|q| q.amps).sum::<f64>() * 1e6, r.iter().filter(|q| q.ok).count() as f64);
        println!("{:5} {:5} {:9.1} {:8.1} {:8.1} {:8.2} {:8.2} {:8.3}", e.1, e.2, worst(mv, 1), worst(mv, 8), worst(mv, 40), worst(mv, 400), worst(r, 1), m / n);
    }
}
