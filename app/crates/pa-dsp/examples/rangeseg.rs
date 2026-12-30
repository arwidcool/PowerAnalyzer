//! Every stay in a range between two times: length, OUT+ at its ends, lowest and highest single sample shown and measured.  rangeseg <raw.bin> <from s> <to s>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (from, to): (f64, f64) = (a[2].parse().unwrap(), a[3].parse().unwrap());
    let data = std::fs::read(&a[1]).unwrap();
    let (mut d, mut p, mut o, mut t0) = (Decoder::new(), Pairer::default(), Vec::new(), None);
    let mut keep: Vec<_> = Vec::new();
    for c in data.chunks(1 << 20) {
        d.feed(c);
        while let Some(f) = d.next_frame() { p.push_frame(&f, &mut o); }
        for q in o.drain(..) { let s = (q.t - *t0.get_or_insert(q.t)) as f64 / 4e5; if s >= from && s <= to { keep.push((s, q)); } }
    }
    let mut i = 0;
    while i < keep.len() {
        let r = keep[i].1.range;
        let e = i + keep[i..].iter().take_while(|q| q.1.range == r).count();
        let (mut lo, mut hi) = (f64::MAX, f64::MIN);
        for q in &keep[i..e] { lo = lo.min(q.1.amps); hi = hi.max(q.1.amps); }
        println!("{:9.4} s {} {:8.3} ms  {:7.3} to {:7.3} V  shown {:10.1} to {:10.1} uA", keep[i].0, ["LOW ", "MID ", "HIGH"][r.min(2) as usize], (e - i) as f64 / 400.0, keep[i].1.volts, keep[e - 1].1.volts, lo * 1e6, hi * 1e6);
        i = e;
    }
}
