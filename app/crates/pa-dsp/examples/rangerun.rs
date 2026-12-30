//! Range changes of every move of OUT+, from the raw samples. A move: OUT+ is 30 mV off its value of 20 ms ago, until it has stood for 100 ms.
//! rangerun <raw.bin> [from s]
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let from: f64 = a.get(2).and_then(|x| x.parse().ok()).unwrap_or(0.0);
    let data = std::fs::read(&a[1]).unwrap();
    let (mut d, mut p, mut o) = (Decoder::new(), Pairer::default(), Vec::new());
    for c in data.chunks(1 << 20) { d.feed(c); while let Some(f) = d.next_frame() { p.push_frame(&f, &mut o); } }
    p.flush(&mut o);
    const W: usize = 80; // 0.2 ms
    let v: Vec<f64> = o.chunks(W).map(|c| c.iter().map(|q| q.volts).sum::<f64>() / c.len() as f64).collect();
    let r: Vec<u8> = o.iter().map(|q| q.range).collect();
    let t0 = o[0].t;
    let (mut i, ms) = (100usize, |k: usize| k as f64 / 5.0);
    let (mut worst, mut n) = ([0.0f64; 3], 0);
    while i < v.len() {
        if (v[i] - v[i - 100]).abs() < 0.03 { i += 1; continue; }
        let b = i;
        let mut quiet = 0;
        while i < v.len() && quiet < 500 { quiet = if (v[i] - v[i - 100]).abs() < 0.01 { quiet + 1 } else { 0 }; i += 1; }
        let e = i.min(v.len());
        let (s, z) = ((b.saturating_sub(25)) * W, (e * W).min(r.len()));
        let mut t = [0usize; 3];
        for &x in &r[s..z] { t[x.min(2) as usize] += 1; }
        let ch: Vec<usize> = (s + 1..z).filter(|&k| r[k] != r[k - 1]).collect();
        let at = (o[s].t - t0) as f64 / 4e5;
        if at >= from {
            let last = (s..z).rev().find(|&k| r[k] != 0).map_or(0.0, |k| (k - s) as f64 / 400.0);
            println!("{at:8.3} s  {:7.3} to {:7.3} V in {:6.1} ms  HIGH {:6.2} ms  MID {:6.2} ms  {:2} changes  LOW for good after {last:6.1} ms", v[b.saturating_sub(25)], v[e - 1], ms(e - b) - 100.0, t[2] as f64 / 400.0, t[1] as f64 / 400.0, ch.len());
            for (w, x) in worst.iter_mut().zip([t[2] as f64 / 400.0, t[1] as f64 / 400.0, ch.len() as f64]) { *w = w.max(x); }
            n += 1;
        }
    }
    println!("{n} moves, longest HIGH {:.2} ms, MID {:.2} ms, most changes {:.0}; {:.1} s", worst[0], worst[1], worst[2], o.len() as f64 / 4e5);
}
