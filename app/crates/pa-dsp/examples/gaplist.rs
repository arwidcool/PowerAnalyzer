//! Every stretch without a value in a raw record: how many of each length and cause, and the first ones with time, voltage and ranges.
//!   gaplist <raw.bin>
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
    let mut n: BTreeMap<(String, usize), usize> = BTreeMap::new();
    let (mut i, mut said, mut points) = (0, 0, 0);
    while i < out.len() {
        if out[i].ok {
            i += 1;
            continue;
        }
        let e = i + out[i..].iter().take_while(|q| !q.ok).count();
        let lost = out[i..e].iter().any(|q| q.cause == Cause::Lost);
        let what = if lost { "lost" } else if out[i..e].iter().any(|q| q.v_only) { "current below the range" } else if out[i..e].iter().all(|q| q.skip) { "short pause" } else { "not measured" };
        *n.entry((what.into(), e - i)).or_default() += 1;
        points += e - i;
        if said < 40 {
            let r = |k: usize| out.get(k).map_or(-1, |q| q.range as i32);
            println!("{:.6} s  {:>6} points  {what}  {:.3} V  range {} to {}", out[i].t as f64 / 4e5, e - i, out[i].volts, if i > 0 { r(i - 1) } else { -1 }, r(e));
            said += 1;
        }
        i = e;
    }
    for ((w, l), c) in &n {
        println!("{c:>6} times {l:>6} points  {w}");
    }
    let changes = out.windows(2).filter(|w| w[0].range != w[1].range).count();
    let ok: Vec<_> = out.iter().filter(|q| q.ok).collect();
    let top = ok.iter().fold(0.0f64, |m, q| m.max(q.volts));
    println!("{} points = {:.2} s, {points} without a value, {changes} range changes, highest {top:.3} V", out.len(), out.len() as f64 / 4e5);
}
