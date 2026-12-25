//! Points without a value over time, why, and the frames there: holes <raw.bin> [ms per line]
use pa_dsp::Pairer;
use pa_proto::Decoder;

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let step = a.get(2).map_or(50, |x| x.parse::<u64>().unwrap()) * 400;
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    let mut fl = std::collections::BTreeMap::<u64, (u16, u16, u16)>::new();
    let mut m = std::collections::BTreeMap::<u64, (f64, f64, f64, f64, f64, f64, f64, String)>::new();
    de.feed(&d);
    let mut eat = |o: &mut Vec<pa_dsp::Point>| for q in o.drain(..) {
        let e = m.entry(q.t / step).or_insert((0.0, 0.0, 0.0, f64::MAX, f64::MIN, 0.0, 0.0, String::new()));
        if q.ok { e.0 += 1.0; e.2 += q.amps; e.3 = e.3.min(q.amps); e.4 = e.4.max(q.amps); } else { e.1 += 1.0; let c = format!("{:?}{}", q.cause, if q.v_only { " v_only" } else if q.skip { " skip" } else { "" }); if !e.7.contains(&c) { e.7 += &c; e.7 += "; "; } }
        e.5 += q.volts; e.6 += 1.0;
    };
    while let Some(f) = de.next_frame() {
        let t = p.frame_time(&f.hdr).0 / step;
        let (mut lo, mut hi) = (u16::MAX, 0);
        for k in 0..f.hdr.count as usize { if f.flags[k] & 7 != 3 { lo = lo.min(f.code(k)); hi = hi.max(f.code(k)); } }
        let e = fl.entry(t).or_insert((0, u16::MAX, 0));
        *e = (e.0 | f.hdr.flags, e.1.min(lo), e.2.max(hi));
        p.push_frame(&f, &mut o);
        eat(&mut o);
    }
    p.flush(&mut o);
    eat(&mut o);
    let all: f64 = m.values().map(|e| e.1).sum();
    println!("{} points without a value", all);
    for (t, e) in &m {
        let f = fl.get(t).copied().unwrap_or_default();
        if e.1 > 0.0 || e.4 - e.3 > 60e-6 || f.0 & 0x80 != 0 {
            println!("{:7} ms: {} ok, {} without [{}], mean {:.2} uA, {:.1} to {:.1} uA, {:.3} V, flags {:#x}, codes {} to {}", t * step / 400, e.0, e.1, e.7, e.2 / e.0.max(1.0) * 1e6, e.3 * 1e6, e.4 * 1e6, e.5 / e.6, f.0, f.1, f.2);
        }
    }
}
