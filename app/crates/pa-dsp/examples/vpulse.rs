//! The pulse at the end of a fall: does its charge show in OUT+? Largest point in MID over 0.5 mA from 4 ms behind the mark on; charge of 0.1 ms around it over the
//! level beside it, nC; and how far OUT+ comes up, by lines of 0.3 ms on both sides, mV; the charge that is with 44 uF, nC. vpulse <record>.. ; SHAPE=1: the points.
#[path = "vsteps.rs"] #[allow(dead_code)] mod vs;
fn main() {
    for n in std::env::args().skip(1) {
        let d = std::fs::read(&n).unwrap();
        let (m, t0) = vs::marks(&d);
        let v = vs::read(&d, 0, &m);
        for (k, &(t, off)) in m.iter().enumerate() {
            let end = m.get(k + 1).map_or(u64::MAX, |x| x.0).min(t + 16_000);
            let (i, j) = (v.partition_point(|p| p.t < t + 1600), v.partition_point(|p| p.t < end));
            if off || i < 1000 || j < i + 1000 || v[i - 1700].range != 0 { continue; }
            let before = vs::level(&v[i - 2600..i - 1700], |p| p.volts);
            let after = vs::level(&v[j - 400..j], |p| p.volts);
            if after > before - 2e-3 || after < before - 0.3 { continue; }
            let Some(q) = (i..j - 200).filter(|&q| v[q].ok && v[q].range == 1).max_by(|a, b| v[*a].amps.total_cmp(&v[*b].amps)) else { continue };
            if v[q].amps < 0.5e-3 { continue; }
            let ua = |a: usize, b: usize| vs::level(&v[a..b], |p| p.amps * 1e6);
            let base = (ua(q - 80, q - 30) + ua(q + 30, q + 80)) / 2.0;
            let c: f64 = v[q - 20..q + 24].iter().map(|p| (p.amps * 1e6 - base) * 2.5e-3).sum();
            // Lines over OUT+ before and behind, at the peak.
            let line = |a: usize, b: usize| { let w = &v[a..b]; let n = w.len() as f64; let mx = (n - 1.0) / 2.0; let my = w.iter().map(|p| p.volts).sum::<f64>() / n; let (s, x) = w.iter().enumerate().fold((0.0, 0.0), |z, (k, p)| (z.0 + (k as f64 - mx) * (p.volts - my), z.1 + (k as f64 - mx).powi(2))); (my, s / x, mx) };
            let (a, b) = (line(q - 140, q - 16), line(q + 20, q + 144));
            let up = (b.0 - b.1 * (b.2 + 20.0)) - (a.0 + a.1 * (140.0 - a.2));
            let shape = if std::env::var("SHAPE").is_ok() { v[q - 24..q + 40].iter().map(|p| format!(" {:.0}", p.amps * 1e6 - base)).collect::<String>() } else { String::new() };
            println!("{:.4} s {:.3} V {:+.1} mV: peak {:.0} uA at {:.2} ms, level {base:.0}, charge {c:.1} nC, OUT+ {:+.2} mV = {:.1} nC{shape}", (t - t0) as f64 / 4e5, before, (after - before) * 1e3, v[q].amps * 1e6, (v[q].t - t) as f64 / 400.0, up * 1e3, up * 44.0e3);
        }
    }
}
