//! LOW: what OUT+ reads over the loop model, by the current, for each set voltage. lcvolt <record>..
#[path = "lcfit.rs"] #[allow(dead_code)] mod fit;
#[path = "lcloop.rs"] #[allow(dead_code)] mod lp;
use lp::{Loop, P};
fn main() { let p: P = [6.023, 41.07, 0.5648, 0.0617, 0.0067, 630.0, 0.202]; let mut g: std::collections::BTreeMap<(i64, i64), (f64, f64, u32)> = Default::default();
    for f in std::env::args().skip(1) { let (v, _) = fit::read(&std::fs::read(&f).unwrap()); let mut k = 0; let mut n = 0;
        while k + 1 < v.len() { if v[k].range != 0 || !v[k].ok { k += 1; continue; } let mut e = k; while e < v.len() && v[e].range == 0 && v[e].ok && v[e].t - v[k].t == (e - k) as u64 { e += 1; }
            // From quiet to quiet or the change of range.
            let q = |a: usize| { let w = &v[a..a + 800]; let (l, h) = w.iter().fold((f64::MAX, f64::MIN), |q, p| (q.0.min(p.amps), q.1.max(p.amps))); h - l < 9e-6 };
            let mut a = k; while a + 2000 < e { if q(a) { let u0 = v[a..a + 800].iter().map(|p| p.volts).sum::<f64>() / 800.0; let i0 = v[a..a + 800].iter().map(|p| p.amps * 1e6).sum::<f64>() / 800.0; if i0.abs() < 6.0 && u0 > 2.0 { let mut l = Loop { reg: p[6] * i0, ..Default::default() }; l.start(); let end = (a + 12000).min(e); let hot = v[a..end].iter().any(|p| p.amps > 30e-6); if hot { n += 1; } for m in a..end { let i = v[m].amps * 1e6; let o = l.step(&p, i); if hot && m > a + 800 { let x = g.entry(((u0 * 10.0).round() as i64, (i / 20.0).round() as i64)).or_default(); x.0 += (v[m].volts - u0) * 1e3 - o; x.1 += ((v[m].volts - u0) * 1e3 - o).powi(2); x.2 += 1; } } a = end; continue; } } a += 400; } k = e; }
        println!("{f}: {n} stretches"); }
    let vs: Vec<i64> = { let mut x: Vec<i64> = g.keys().map(|k| k.0).collect(); x.dedup(); x }; println!("uA    {}", vs.iter().map(|v| format!("{:>14.1}", *v as f64 / 10.0)).collect::<String>());
    for i in -3..29 { println!("{:4} {}", i * 20, vs.iter().map(|v| g.get(&(*v, i)).filter(|x| x.2 > 60).map_or("             -".into(), |x| format!("{:+7.2} ({:5})", x.0 / x.2 as f64, x.2))).collect::<String>()); } }
