//! The voltage loop as MID shows it, fitted on data at 9600 baud: the load has the levels 0, 74 and 147 uA. lcmid fit <secs> <record> <from> <to> | lcmid score <record> <from> <to> <params>
#[path = "lcfit.rs"] #[allow(dead_code)] mod fit;
#[path = "lcloop.rs"] #[allow(dead_code)] mod lp;
use lp::{Loop, P, T};
const LEV: f64 = 73.7; const H: usize = 8; const B: usize = 8;
/// i: uA. Gives distance from the nearest level near changes, and the lowest and highest load in B-point means.
fn score(p: &P, c: f64, runs: &[Vec<f64>], none: bool) -> [f64; 3] {
    let (mut s, mut n, mut lo, mut hi) = (0.0, 0.0, 0.0f64, 0.0f64);
    for i in runs { let mut l = Loop { reg: p[6] * i[..400].iter().sum::<f64>() / 400.0, ..Default::default() }; l.start(); let mut sum = vec![0.0]; let mut z = vec![0.0; i.len()]; let mut y = 0.0; let mut m = vec![0.0];
        for (k, x) in i.iter().enumerate() { let o = if none { 0.0 } else { l.step(p, *x) }; if !o.is_finite() || o.abs() > 1e3 { return [1e6; 3]; } sum.push(sum[k] + o); let d = (o - y) / 0.3; y += d * T; z[k] = x - c * 0.0964 * d; }
        for k in 0..i.len() { let x = if k < H || k + H >= i.len() { i[k] } else { z[k] - c * 1.0092 * ((sum[k + H + 1] - sum[k + 1]) - (sum[k] - sum[k - H])) / H as f64 / ((H as f64 + 1.0) * T) }; m.push(m[k] + x); }
        let mut act = 0; let raw = |k: usize| i[k..k + 20].iter().sum::<f64>() / 20.0; let mut last = raw(0);
        for k in (4000..i.len() - 100).step_by(B) { if k % 40 == 0 { let r = raw(k); if (r - last).abs() > 45.0 { act = k; } last = r; } if act == 0 || k > act + 240 { continue; } let x = (m[k + B] - m[k]) / B as f64; let d = x - (x / LEV).round().clamp(0.0, 2.0) * LEV; s += d.abs().min(60.0).powi(2); n += 1.0; if x < 260.0 { lo = lo.min(x); } hi = hi.max(x); } }
    [(s / n).sqrt(), lo, hi]
}
fn runs(f: &str, a: f64, b: f64) -> Vec<Vec<f64>> { let (v, _) = fit::read(&std::fs::read(f).unwrap()); let t0 = v[0].t; let mut o: Vec<Vec<f64>> = vec![vec![]]; for p in &v { let t = (p.t - t0) as f64 / 4e5; if t >= a && t < b { if p.range == 1 && p.ok { o.last_mut().unwrap().push(p.amps * 1e6); } else if !o.last().unwrap().is_empty() { o.push(vec![]); } } } o.into_iter().filter(|x| x.len() > 40000).map(|x| x[2000..x.len() - 400].to_vec()).collect() }
fn main() {
    let a: Vec<String> = std::env::args().collect(); let g = |i: usize| a[i].parse::<f64>().unwrap();
    if a[1] == "score" { let r = runs(&a[2], g(3), g(4)); let p: P = std::array::from_fn(|i| g(5 + i)); println!("{} runs; as measured {:.1?}; load {:.1?}", r.len(), score(&p, g(12), &r, true), score(&p, g(12), &r, false)); return; }
    let r = runs(&a[3], g(4), g(5)); println!("{} runs, as measured {:.1?}", r.len(), score(&lp::LO, 43.93, &r, true)); let secs = g(2) as u64;
    let lo = [0.05, 0.3, 0.002, 0.002, 0.002, 1e5, 0.00201, 43.92]; let hi = [400.0, 400.0, 2.0, 2.0, 2.0, 2e5, 0.00203, 43.94];
    let hs: Vec<_> = (0..4u64).map(|th| { let r2 = r.clone(); std::thread::spawn(move || { let mut s = 0x9E3779B97F4A7C15u64.wrapping_mul(th + 5); let mut r = move || { s ^= s << 13; s ^= s >> 7; s ^= s << 17; (s >> 11) as f64 / (1u64 << 53) as f64 };
        let at = |w: &[f64]| -> [f64; 8] { std::array::from_fn(|i| (f64::ln(lo[i]) + f64::ln(hi[i] / lo[i]) * w[i].clamp(0.0, 1.0)).exp()) }; let co = |w: &[f64]| { let x = at(w); let p: P = std::array::from_fn(|i| x[i]); score(&p, x[7], &r2, false)[0] };
        let np = 24; let mut w: Vec<Vec<f64>> = (0..np).map(|_| (0..8).map(|_| r()).collect()).collect(); let mut c: Vec<f64> = w.iter().map(|x| co(x)).collect(); let t = std::time::Instant::now();
        while t.elapsed().as_secs() < secs { for i in 0..np { let b = (0..np).min_by(|x, y| c[*x].total_cmp(&c[*y])).unwrap(); let (x, y) = ((r() * np as f64) as usize, (r() * np as f64) as usize); let g = 0.4 + 0.5 * r(); let z: Vec<f64> = (0..8).map(|k| if r() < 0.85 { w[i][k] + 0.6 * g * (w[b][k] - w[i][k]) + g * (w[x][k] - w[y][k]) } else { w[i][k] }).collect(); let v = co(&z); if v < c[i] { c[i] = v; w[i] = z; } } }
        let b = (0..np).min_by(|x, y| c[*x].total_cmp(&c[*y])).unwrap(); let x = at(&w[b]); let p: P = std::array::from_fn(|i| x[i]); (x, score(&p, x[7], &r2, false)) }) }).collect();
    let mut r: Vec<_> = hs.into_iter().map(|h| h.join().unwrap()).collect(); r.sort_by(|a, b| a.1[0].total_cmp(&b.1[0])); for (p, s) in r { println!("{p:.5?} score {s:.2?}"); }
}
