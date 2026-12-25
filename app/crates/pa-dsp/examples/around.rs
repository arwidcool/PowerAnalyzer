//! The page's points at every change of range: around <raw.bin> <from s> <to s> [uA: only changes with a point over this]
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (from, to): (f64, f64) = (a[2].parse().unwrap(), a[3].parse().unwrap());
    let lim: f64 = a.get(4).map_or(0.0, |x| x.parse().unwrap());
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new());
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); }
    }
    p.flush(&mut o);
    v.append(&mut o);
    let t0 = v[0].t as f64;
    let s: Vec<f64> = v.iter().map(|q| (q.t as f64 - t0) / 4e5).collect();
    let (mut n, mut big, mut shown, mut worst) = (0, 0, 0, 0f64);
    for k in 12..v.len().saturating_sub(24) {
        if s[k] < from || s[k] > to || v[k].range as u32 == v[k - 1].range as u32 { continue; }
        n += 1;
        let w = &v[k - 10..k + 20];
        let m = w.iter().filter(|q| q.ok).map(|q| (q.amps as f64 * 1e6).abs()).fold(0., f64::max);
        worst = worst.max(m);
        if m <= lim { continue; }
        big += 1;
        if shown < 4 {
            shown += 1;
            println!("{:.5} s: {}", s[k], w.iter().map(|q| format!("{}{:.0}{}", ["L", "M", "H", "?"][(q.range as usize).min(3)], q.amps as f64 * 1e6, if q.ok { "" } else { "x" })).collect::<Vec<_>>().join(" "));
        }
    }
    println!("{n} changes, {big} with a point over {lim} uA, worst {worst:.0} uA");
}
