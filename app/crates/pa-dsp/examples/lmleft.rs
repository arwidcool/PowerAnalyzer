//! What is left of the spike at each change LOW to MID, single samples: highest and lowest shown in the first 0.7 ms and in 0.7 ms of quiet MID later, both
//! against the quiet level, uA, and as measured. Then the last 0.8 ms of MID before LOW against 0.8 ms ahead of it. lmleft <record>... [list]
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn read(d: &[u8], plain: bool) -> Vec<Point> { let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new()); p.plain = plain; for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } } p.flush(&mut o); v.append(&mut o); v }
fn mid(v: &[Point]) -> f64 { let mut x: Vec<f64> = v.iter().map(|p| p.amps * 1e6).collect(); x.sort_by(f64::total_cmp); x[x.len() / 2] }
fn ends(v: &[Point], l: f64) -> (f64, usize, f64, usize) { let mut e = (f64::MIN, 0, f64::MAX, 0); for (k, p) in v.iter().enumerate() { let x = p.amps * 1e6 - l; if x > e.0 { e.0 = x; e.1 = k; } if x < e.2 { e.2 = x; e.3 = k; } } e }
fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect(); let list = a.iter().any(|x| x == "list");
    for f in a.iter().filter(|x| *x != "list") {
        let d = std::fs::read(f).unwrap(); let (raw, v) = std::thread::scope(|s| { let h = s.spawn(|| read(&d, true)); let v = read(&d, false); (h.join().unwrap(), v) }); assert_eq!(raw.len(), v.len()); println!("{}", f.rsplit('/').next().unwrap());
        for up in [true, false] {
            let mut r = vec![];
            for k in 1000..v.len().saturating_sub(1200) { let (x, y) = (v[k - 1].range, v[k].range); if v[k].volts < 3.0 || v[k].t < v[k - 1].t || (x, y) != if up { (0, 1) } else { (1, 0) } { continue; }
                let (near, far) = if up { (k..k + 280, k + 560..k + 840) } else { (k - 320..k, k - 700..k - 380) }; let all = near.start.min(far.start)..near.end.max(far.end); if v[all.clone()].iter().any(|p| p.range != 1 || !p.ok) || v[all.end - 1].t - v[all.start].t != (all.len() - 1) as u64 { continue; }
                if (v[all.start].volts - v[all.end - 1].volts).abs() > 0.03 { continue; }
                let l = mid(&v[far.clone()]); let e = ends(&v[near.clone()], l); let q = ends(&v[far], l); let m = ends(&raw[near], mid(&raw[k..k + 1])); let mr = if up { ends(&raw[k..k + 280], l) } else { ends(&raw[k - 320..k], l) }; let _ = m; let low = if up { mid(&raw[k - 6..k]) } else { l }; r.push((v[k].t as f64 * 2.5e-6, low, e, q, mr)); }
            if r.is_empty() { println!("  {}: none that last long enough", if up { "LOW to MID" } else { "MID to LOW" }); continue; }
            for (name, sel) in [("load over 100 uA", true), ("no load", false)] { let g: Vec<_> = r.iter().filter(|x| (x.1 > 100.0) == sel).collect(); if g.is_empty() { continue; }
                let h = |f: &dyn Fn(&(f64, f64, (f64, usize, f64, usize), (f64, usize, f64, usize), (f64, usize, f64, usize))) -> f64| { let mut x: Vec<f64> = g.iter().map(|q| f(q)).collect(); x.sort_by(|a, b| b.total_cmp(a)); (x[0], x[x.len() / 2]) };
                println!("  {} {:17} {:4} changes. highest, worst and middle one: measured {:?}, shown {:?}, quiet MID {:?}. lowest: measured {:?}, shown {:?}, quiet {:?}", if up { "LOW to MID" } else { "MID to LOW" }, name, g.len(), r2(h(&|q| q.4 .0)), r2(h(&|q| q.2 .0)), r2(h(&|q| q.3 .0)), r2(h(&|q| -q.4 .2)), r2(h(&|q| -q.2 .2)), r2(h(&|q| -q.3 .2)));
                let mut t = [0u32; 14]; for q in &g { t[(q.2 .1 / 24).min(13)] += 1; } println!("      highest shown sits at, per 60 us: {t:?}"); }
            if list { for q in &r { println!("    {:9.5} s LOW {:4.0}: shown {:+6.0} at {:3} us, {:+6.0} at {:3} us; quiet {:+5.0} {:+5.0}; measured {:+6.0} {:+6.0}", q.0, q.1, q.2 .0, q.2 .1 as f64 * 2.5, q.2 .2, q.2 .3 as f64 * 2.5, q.3 .0, q.3 .2, q.4 .0, q.4 .2); } }
        }
    }
}
fn r2(x: (f64, f64)) -> (i64, i64) { (x.0.round() as i64, x.1.round() as i64) }
