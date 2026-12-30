//! Every sample over a limit, shown and measured, grouped with 1 ms between; the range before and at it. lmhigh <record> <mA> [show at s]
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn read(d: &[u8], plain: bool) -> Vec<Point> { let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new()); p.plain = plain; for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } } p.flush(&mut o); v.append(&mut o); v }
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let lim: f64 = a[2].parse().unwrap();
    let (m, s) = std::thread::scope(|t| { let h = t.spawn(|| read(&d, true)); let s = read(&d, false); (h.join().unwrap(), s) });
    let t = |k: usize| (s[k].t - s[0].t) as f64 * 2.5e-6;
    let ma = |p: &Point| p.amps as f64 * 1e3;
    if let Some(at) = a.get(3).map(|x| x.parse::<f64>().unwrap()) {
        let k = (0..s.len()).find(|&k| t(k) >= at).unwrap();
        for i in k - 12..k + 60 { println!("{:12.6} s range {} OUT+ {:.4} V measured {:9.3} shown {:9.3} mA", t(i), s[i].range, s[i].volts, ma(&m[i]), ma(&s[i])); }
        return;
    }
    let (mut k, mut n) = (0, 0);
    while k < s.len() {
        if ma(&s[k]) < lim && ma(&m[k]) < lim { k += 1; continue; }
        let from = k; let (mut top, mut raw, mut q, mut last) = ((0.0, k), (0.0, k), 0.0, k);
        while k < s.len() && k - last < 400 { let (x, y) = (ma(&s[k]), ma(&m[k])); if x > top.0 { top = (x, k); } if y > raw.0 { raw = (y, k); } if x >= lim || y >= lim { last = k; } q += x * 2.5e-3; k += 1; }
        n += 1;
        if n <= 4000 { println!("{:11.5} s before {} at the top {}: shown {:8.2} mA, measured {:8.2} mA, lasts {:7.1} us, {:7.2} uC", t(from), s[from.saturating_sub(12)].range, s[top.1].range, top.0, raw.0, (last - from) as f64 * 2.5, q); }
    }
    println!("{n} places over {lim} mA in {:.1} s", t(s.len() - 1));
}
