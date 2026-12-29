//! Nothing connected: what OUT+ reads over level + charge / C, by the current at that moment, for rises and falls. lcmap <record> <C uF>
use pa_proto::{Channel, Decoder};
#[path = "lcfit.rs"] #[allow(dead_code)] mod fit;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    if a[2] == "codes" { let (f0, f1): (f64, f64) = (a[3].parse().unwrap(), a[4].parse().unwrap()); let (mut de, mut p, mut o) = (Decoder::new(), pa_dsp::Pairer::default(), vec![]); for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { let mut at = p.data_time(&f.hdr); p.push_frame(&f, &mut o); o.clear(); for k in 0..f.hdr.count as usize { at += pa_dsp::pair::pause_before(&f.hdr, f.flags, k); let s = at as f64 / 4e6; if s >= f0 && s < f1 { let ch = Channel::from_flag(f.flags[k]); println!("{s:.6} {ch:?} {:02x} {} {:.3}", f.flags[k], f.code(k), if ch == Channel::Volt { p.conv.volts(f.code(k)) * 1e3 } else { p.conv.amps(ch, f.code(k), 3.3).unwrap_or(0.0) * 1e6 }); } at += 4; } } } return; }
    let c: f64 = a[2].parse::<f64>().unwrap() * 1e-6;
    let (v, mv) = fit::read(&d);
    let mut g: std::collections::BTreeMap<(u8, i64), (f64, f64, u32)> = Default::default();
    for t in mv {
        let k = v.partition_point(|p| p.t < t); let (i, j) = (k.saturating_sub(4000), (k + 24000).min(v.len()));
        if v[i..j].iter().any(|p| p.range != 0) { continue; }
        // The current's own zero from the rest ahead of the step.
        let n = 3600.0; let i0 = v[i..i + 3600].iter().map(|p| p.amps).sum::<f64>() / n; let v0 = v[i..i + 3600].iter().map(|p| p.volts).sum::<f64>() / n;
        let up = v[j - 1].volts > v[i].volts + 0.005; let dn = v[j - 1].volts < v[i].volts - 0.005; if !up && !dn { continue; }
        let peak = v[k..j].iter().map(|p| p.amps).fold(0.0, f64::max); let kind = if dn { 0 } else if peak < 3e-4 { 1 } else { 2 };
        let (mut q, mut past) = (0.0, false);
        for n in i..j { let x = v[n].amps - i0; q += x * 2.5e-6; if n > k && (if dn { x < -45e-6 } else { x > 0.9 * peak }) { past = true; }
            let b = (x * 1e6 / 20.0).round() as i64; let e = g.entry((kind * 2 + past as u8, b)).or_default(); e.0 += (v[n].volts - v0 - q / c) * 1e3; e.1 += x * 1e6; e.2 += 1; }
    }
    for ((k, _), e) in g { println!("{} {}: {:7.1} uA  {:+6.3} mV  n {}", ["fall", "10 mV", "20 mV"][(k / 2) as usize], ["to the top", "behind it "][(k % 2) as usize], e.1 / e.2 as f64, e.0 / e.2 as f64, e.2); }
}
