//! Noise of C dV/dt by window at rest, and how far a loop started late is from one that ran on, by its age. lcset <record> <from> <to> <range>
#[path = "lcfit.rs"] #[allow(dead_code)] mod fit;
#[path = "lcloop.rs"] #[allow(dead_code)] mod lp;
use lp::{Loop, P, T};
fn main() { let a: Vec<String> = std::env::args().collect(); let r: u8 = a[4].parse().unwrap(); let p: P = if r == 0 { [6.023, 41.07, 0.5648, 0.0617, 0.0067, 630.0, 0.202] } else { [293.94, 6.0393, 0.0086, 0.002, 0.0076, 1e5, 0.00202] };
    let (v, _) = fit::read(&std::fs::read(&a[1]).unwrap()); let t0 = v[0].t; let (x, y): (f64, f64) = (a[2].parse().unwrap(), a[3].parse().unwrap());
    let i: Vec<f64> = v.iter().filter(|q| { let t = (q.t - t0) as f64 / 4e5; t >= x && t < y && q.range == r && q.ok }).map(|q| q.amps * 1e6).collect();
    let mut l = Loop { reg: p[6] * i[0], ..Default::default() }; l.start(); let mut o = vec![]; let mut st = vec![]; for (k, x) in i.iter().enumerate() { if k % 997 == 0 { st.push(l.clone()); } o.push(l.step(&p, *x)); }
    let mut s = vec![0.0]; for (k, x) in o.iter().enumerate() { s.push(s[k] + x); } let c = 43.93 * 1.0092; println!("{} points", i.len());
    for h in [12usize, 16, 20, 28, 40, 56, 80, 112, 160, 224, 320, 448, 640] { let (mut q, mut m, mut at, mut n) = (0.0, 0.0f64, 0, 0.0); for k in 40000..i.len() - 700 { let g = c * ((s[k + h + 1] - s[k + 1]) - (s[k] - s[k - h])) / h as f64 / ((h as f64 + 1.0) * T); q += g * g; n += 1.0; if g.abs() > m { m = g.abs(); at = k; } } let sd = f64::sqrt(q / n); println!("  h {h:4}: {sd:8.4} uA rms, largest single {m:8.3} ({:.1} times) at {:.5} s", m / sd, x + at as f64 / 4e5); }
    let mut w = vec![[0.0f64; 3]; 40]; for j in 40..st.len() - 20 { let k0 = j * 997; let mut z = Loop { reg: p[6] * i[k0..k0 + 8].iter().sum::<f64>() / 8.0, ..Default::default() }; z.start(); let mut d = vec![]; for k in k0..k0 + 8040 { d.push(z.step(&p, i[k]) - o[k]); } for b in 0..40 { let g = c * (d[b * 200 + 39] - d[b * 200]) / (39.0 * T); w[b][0] += g * g; w[b][1] = w[b][1].max(g.abs()); w[b][2] += 1.0; } }
    println!("  started late, age ms: error rms, largest uA"); for b in (0..40).step_by(if r == 0 { 2 } else { 2 }) { print!("  {:.1}: {:.1} {:.1};", b as f64 * 0.5, (w[b][0] / w[b][2]).sqrt(), w[b][1]); } println!(); }
