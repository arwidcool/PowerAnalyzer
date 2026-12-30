//! Every change between LOW and MID, every sample from 1 ms ahead of it to 1 ms behind it, both sides: the highest and the lowest shown and measured against the
//! load around it (LOW's own level, middle of 0.3 ms on that side), with its time; by LOW current, and the worst ones. lmboth <record> [n]
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn read(d: &[u8], plain: bool) -> Vec<Point> { let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new()); p.plain = plain; for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } } p.flush(&mut o); v.append(&mut o); v }
fn main() {
    let a: Vec<String> = std::env::args().collect(); let n: usize = a.get(2).map_or(8, |x| x.parse().unwrap()); let d = std::fs::read(&a[1]).unwrap(); let (raw, v) = std::thread::scope(|s| { let h = s.spawn(|| read(&d, true)); let v = read(&d, false); (h.join().unwrap(), v) });
    for up in [true, false] { let mut r: Vec<(f64, f64, [f64; 8])> = vec![]; let mut left = 0;
        for k in 800..v.len().saturating_sub(800) { if (v[k - 1].range, v[k].range) != if up { (0, 1) } else { (1, 0) } || v[k].volts < 3.0 { continue; }
            if v[k - 400..k].iter().any(|p| p.range != v[k - 1].range) || v[k..k + 400].iter().any(|p| p.range != v[k].range) || (v[k - 400].volts - v[k + 399].volts).abs() > 0.03 { left += 1; continue; }
            let mut l: Vec<f64> = if up { &raw[k - 6..k] } else { &raw[k + 280..k + 400] }.iter().map(|p| p.amps * 1e6).collect(); l.sort_by(f64::total_cmp); let l = l[l.len() / 2]; let mut e = [0.0; 8]; let mut b = [f64::MIN, f64::MAX];
            for i in k - 400..k + 400 { let (s, m) = (v[i].amps * 1e6 - l, raw[i].amps * 1e6 - l); let t = (i as f64 - k as f64) * 2.5; if s > b[0] { b[0] = s; e[0] = s; e[1] = t; e[4] = m; } if s < b[1] { b[1] = s; e[2] = s; e[3] = t; e[5] = m; } e[6] = e[6].max(m); e[7] = e[7].min(m); }
            r.push((v[k].t as f64 * 2.5e-6, l, e)); }
        println!("{}: {} changes, {left} left out (range lasts under 1 ms or the set voltage moves)", if up { "LOW to MID" } else { "MID to LOW" }, r.len());
        for (x, y) in [(-50., 15.), (15., 35.), (35., 60.), (60., 90.), (90., 120.), (120., 150.), (150., 250.)] { let g: Vec<_> = r.iter().filter(|q| q.1 >= x && q.1 < y).collect(); if g.is_empty() { continue; } let h = g.iter().max_by(|p, q| p.2[0].total_cmp(&q.2[0])).unwrap(); let w = g.iter().min_by(|p, q| p.2[2].total_cmp(&q.2[2])).unwrap(); let bad = g.iter().filter(|q| q.2[0] > 400.0 || q.2[2] < -400.0).count();
            println!("  LOW {x:4.0} to {y:3.0} uA {:3}: highest shown {:+6.0} at {:+6.1} us (measured {:+6.0}), lowest {:+6.0} at {:+6.1} us (measured {:+6.0}); over 400 uA off: {bad}", g.len(), h.2[0], h.2[1], h.2[4], w.2[2], w.2[3], w.2[5]); }
        r.sort_by(|p, q| q.2[0].max(-q.2[2]).total_cmp(&p.2[0].max(-p.2[2]))); for q in r.iter().take(n) { println!("    {:9.5} s LOW {:4.0}: {:+6.0} at {:+6.1} us (measured {:+6.0}), {:+6.0} at {:+6.1} us (measured {:+6.0})", q.0, q.1, q.2[0], q.2[1], q.2[4], q.2[2], q.2[3], q.2[5]); } }
}
