//! A start as the page draws it, per ms: volts and amps at the leads, and the raw current of the unit's own 47 uF beside it.
//!   first <raw.bin> [ms before] [ms after]
use pa_dsp::Pairer;
use pa_proto::{Decoder, F_AWAY};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    let mut edge = 0usize;
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let away = f.hdr.flags & F_AWAY != 0;
            p.push_frame(&f, &mut o);
            if away {
                edge = o.len();
            }
        }
    }
    p.flush(&mut o);
    let g = |k: usize, v: f64| a.get(k).map_or(v, |s| s.parse().unwrap());
    if edge == 0 {
        edge = o.iter().position(|q| q.volts > 0.3).unwrap_or(0);
    }
    let sps = 400.0;
    let lo = edge.saturating_sub((g(2, 16.0) * sps) as usize);
    for (k, c) in o[lo..].chunks(400).take((g(2, 16.0) + g(3, 60.0)) as usize).enumerate() {
        let ok: Vec<_> = c.iter().filter(|q| q.ok).collect();
        let n = ok.len().max(1) as f64;
        let (mn, mx) = ok.iter().fold((f64::MAX, f64::MIN), |m, q| (m.0.min(q.amps), m.1.max(q.amps)));
        println!("{:4} ms  {:.3} V  {:9.3} mA  ({:.3} to {:.3})", k as i64 - g(2, 16.0) as i64, ok.iter().map(|q| q.volts).sum::<f64>() / n, ok.iter().map(|q| q.amps).sum::<f64>() / n * 1e3, mn * 1e3, mx * 1e3);
    }
}
