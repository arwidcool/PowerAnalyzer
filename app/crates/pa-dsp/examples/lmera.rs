//! lmera out <record> <file>: every point as shown. lmera cmp <old> <new>: what differs, by the time from the nearest change between LOW and MID.
use pa_dsp::Pairer;
use pa_proto::Decoder;
use std::io::Write;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    if a[1] == "out" { let d = std::fs::read(&a[2]).unwrap(); let mut w = std::io::BufWriter::new(std::fs::File::create(&a[3]).unwrap()); let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]); p.plain = a.len() > 4;
        let mut put = |o: &mut Vec<pa_dsp::Point>| for q in o.drain(..) { w.write_all(&q.t.to_le_bytes()).unwrap(); w.write_all(&q.amps.to_le_bytes()).unwrap(); w.write_all(&(q.range as u64 | (q.ok as u64) << 8).to_le_bytes()).unwrap(); };
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); put(&mut o); } } p.flush(&mut o); put(&mut o); return; }
    let rd = |n: &str| -> Vec<(u64, f64, u64)> { std::fs::read(n).unwrap().chunks_exact(24).map(|c| (u64::from_le_bytes(c[..8].try_into().unwrap()), f64::from_le_bytes(c[8..16].try_into().unwrap()), u64::from_le_bytes(c[16..].try_into().unwrap()))).collect() };
    let (x, y) = (rd(&a[2]), rd(&a[3])); let raw = a.get(4).map(|n| rd(n)); let mut off: Vec<[Vec<f64>; 3]> = (0..16).map(|_| Default::default()).collect(); assert_eq!(x.len(), y.len());
    let sw: Vec<(u64, bool)> = (1..x.len()).filter(|&k| (x[k].2 & 255) != (x[k - 1].2 & 255) && (x[k].2 & 255) < 2 && (x[k - 1].2 & 255) < 2).map(|k| (x[k].0, x[k].2 & 255 == 1)).collect();
    let (mut n, mut hist, mut far) = (0u64, [[0u64; 8]; 2], vec![]);
    for (at, (p, q)) in x.iter().zip(&y).enumerate() { assert_eq!((p.0, p.2), (q.0, q.2)); if (p.1 - q.1).abs() < 1e-9 { continue; } n += 1;
        let k = sw.partition_point(|s| s.0 <= p.0); let b = k.checked_sub(1).map_or(1 << 40, |k| p.0 - sw[k].0); let f = sw.get(k).map_or(1 << 40, |s| s.0 - p.0);
        let (side, d) = if f < b && f < 400 { (0, f) } else { (1, b) }; let i = [40, 80, 160, 320, 410, 800, 4000].partition_point(|l| *l < d); hist[side][i] += 1; if let Some(r) = &raw { let o = &mut off[side * 8 + i]; let r = r[at].1; o[0].push((p.1 - r).abs() * 1e6); o[1].push((q.1 - r).abs() * 1e6); o[2].push((q.1 - p.1).abs() * 1e6); } if i > 4 || (side == 0 && i > 2) { far.push((p.0 as f64 / 4e5, side, d, p.1 * 1e6, q.1 * 1e6)); } }
    println!("{} of {} points differ, {} changes; before a change, behind it, up to 0.1 0.2 0.4 0.8 1.02 2 10 ms and later: {hist:?}", n, x.len(), sw.len());
    for (i, o) in off.iter_mut().enumerate() { if o[0].is_empty() { continue; } let c = o.iter_mut().map(|v| { v.sort_by(f64::total_cmp); format!("{:6.0} {:6.0} {:6.0}", v[v.len() / 2], v[v.len() * 9 / 10], v[v.len() - 1]) }).collect::<Vec<_>>(); println!("  {} to {} ms: from measured, old {} | new {} | moved by {}", ["before", "behind"][i / 8], ["0.1", "0.2", "0.4", "0.8", "1", "2", "10", "more"][i % 8], c[0], c[1], c[2]); }
    far.sort_by(|a, b| (b.3 - b.4).abs().total_cmp(&(a.3 - a.4).abs())); for f in far.iter().take(6) { println!("   {:.4} s {} {} points: {:.1} -> {:.1} uA", f.0, ["before", "behind"][f.1], f.2, f.3, f.4); }
}
