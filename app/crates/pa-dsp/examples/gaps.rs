//! Points without a value in a raw record, split by cause, and every stretch over 5 ms.
//!   gaps <raw.bin>
use pa_dsp::{pair::Cause, Pairer};
use pa_proto::Decoder;
use std::collections::BTreeMap;

fn main() {
    let data = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
    d.feed(&data);
    while let Some(f) = d.next_frame() {
        p.push_frame(&f, &mut out);
    }
    p.flush(&mut out);
    let mut n: BTreeMap<&str, usize> = BTreeMap::new();
    let (mut at, mut was) = (0, "");
    for (i, q) in out.iter().enumerate() {
        let c = match (q.ok, q.v_only, q.cause) {
            (true, ..) => "",
            (_, true, _) => "current below the range",
            (.., Cause::Lost) => "lost",
            (.., Cause::Skipped) => "skipped",
            (.., Cause::Unmeasured | Cause::Below) => "not measured",
        };
        if c != was {
            if !was.is_empty() && i - at > 2000 {
                println!("{:.4} s after the start: {:.2} ms {was}", out[at].t as f64 / 4e5, (i - at) as f64 / 400.0);
            }
            (at, was) = (i, c);
        }
        if !c.is_empty() {
            *n.entry(c).or_default() += 1;
        }
    }
    let bad = out.windows(2).filter(|w| w[1].t != w[0].t + 1).count();
    let (v, k) = out.iter().filter(|q| q.ok).fold((0.0, 0), |(v, k), q| (v + q.volts, k + 1));
    println!("{} points, {n:?}, {bad} breaks in time, mean {:.6} V", out.len(), v / k as f64);
}
