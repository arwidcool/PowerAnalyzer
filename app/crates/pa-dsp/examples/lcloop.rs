//! The voltage loop in LOW, fitted: OUT+ from the measured current alone (OUT+ = regulator - 202 ohm x current, regulator = loop of OUT+), against the
//! readings of OUT+ less what the current adds to them. lcloop fit <secs> <record>.. | lcloop show <record> <from s> <to s> <out>
#[path = "lcfit.rs"] #[allow(dead_code)] mod fit;
use pa_dsp::Point;
pub const F: [(f64, f64); 27] = [(-50., 0.70), (-40., 0.52), (-20., 0.26), (0., 0.), (20., 0.30), (40., 0.76), (60., 1.13), (80., 1.44), (90., 1.8), (100., 2.33), (120., 3.21), (140., 3.92), (160., 4.62), (180., 5.18), (200., 5.56), (220., 5.95), (240., 6.10), (260., 6.12), (280., 6.08), (300., 5.88), (320., 5.66), (340., 5.4), (360., 5.1), (380., 4.75), (400., 4.2), (420., 4.7), (440., 5.5)];
pub fn f(x: f64) -> f64 { let k = F.partition_point(|p| p.0 <= x).clamp(1, F.len() - 1); let (a, b) = (F[k - 1], F[k]); a.1 + (b.1 - a.1) * ((x - a.0) / (b.0 - a.0)).clamp(0.0, 1.0) }
pub const T: f64 = 2.5e-3; // ms
/// K 1/ms, P, lag ms, zero ms, pole ms, fall mV/ms, R kohm
pub type P = [f64; 7];
pub const LO: P = [1.0, 2.0, 0.02, 0.02, 0.005, 5.0, 0.18]; pub const HI: P = [200.0, 200.0, 2.0, 8.0, 3.0, 3000.0, 0.23];
#[derive(Default, Clone)] pub struct Loop { pub o: f64, pub s: f64, pub q: f64, pub reg: f64 }
impl Loop { /// At rest with this much on the shunt.
    pub fn start(&mut self) { self.q = self.reg; }
    pub fn step(&mut self, p: &P, i: f64) -> f64 { let o = self.reg - p[6] * i; self.o = o; self.s += T / p[4] * (o - self.s); let x = self.s + p[3] / p[4] * (o - self.s); self.q -= T * p[0] * x; let want = self.q - p[1] * x; self.reg += ((want - self.reg) * (T / p[2]).min(1.0)).max(-p[5] * T); o } }
/// Stretches: current from rest, uA, and OUT+ from rest without the part of the current, mV.
pub fn events(v: &[Point]) -> Vec<(f64, Vec<(f64, f64)>)> {
    let mut e = vec![]; let mut k = 4000; let n = v.len();
    let quiet = |a: usize, b: usize| { let (l, h) = v[a..b].iter().fold((f64::MAX, f64::MIN), |q, p| (q.0.min(p.amps), q.1.max(p.amps))); h - l < 7e-6 };
    while k + 16000 < n { if (v[k].amps - v[k - 400].amps).abs() > 12e-6 && quiet(k - 3200, k - 480) {
            let i = k - 2000; let m = 1500.0; let i0 = v[i..i + 1500].iter().map(|p| p.amps * 1e6).sum::<f64>() / m; let u0 = v[i..i + 1500].iter().map(|p| p.volts * 1e3 - f(p.amps * 1e6)).sum::<f64>() / m;
            let j = i + 14000; if v[i..j].iter().all(|p| p.range == 0 && p.ok) { e.push((v[i].t as f64 / 4e5, v[i..j].iter().map(|p| (p.amps * 1e6 - i0, p.volts * 1e3 - f(p.amps * 1e6) - u0)).collect())); } k += 14000; } else { k += 40; } }
    e
}
fn cost(p: &P, e: &[(f64, Vec<(f64, f64)>)]) -> f64 { let (mut s, mut n) = (0.0, 0.0); for (_, w) in e { let mut l = Loop::default(); let (mut c, mut m) = (0.0, 0); for x in w { c += x.1 - l.step(p, x.0); m += 1; if m == 20 { c /= 20.0; s += c * c; n += 1.0; c = 0.0; m = 0; } if !l.o.is_finite() || l.o.abs() > 1e4 { return 1e9; } } } (s / n).sqrt() }
/// Load over windows of `h` points to each side, uA, from OUT+ of the model. The capacitor as slope.rs has it: 1.0092 C at once, 0.0964 C behind 0.3 ms, 0.0106 C behind 10 ms.
fn load(o: &[f64], i: &[f64], h: usize, c: f64) -> Vec<f64> { let n = o.len(); let mut s = vec![0.0; n + 1]; let mut z = vec![0.0; n]; let (mut y, mut x) = (0.0, 0.0); for k in 0..n { s[k + 1] = s[k] + o[k]; let (d, e) = ((o[k] - y) / 0.3, (o[k] - x) / 10.0); y += d * T; x += e * T; z[k] = 0.0964 * d + 0.0106 * e; }
    (0..n).map(|k| if k < h || k + h >= n { f64::NAN } else { i[k] - c * (z[k] + 1.0092 * ((s[k + h + 1] - s[k + 1]) - (s[k] - s[k - h])) / h as f64 / ((h as f64 + 1.0) * T)) }).collect() }
/// [OUT+ against its readings mV; the load over 50 us each side from the nearest of the levels 0, A, 2 A, uA, far ones count 30; the same over 160 us where the level lasts; largest single one of those; A]
fn score(p: &P, c: f64, e: &[(f64, Vec<(f64, f64)>)]) -> [f64; 5] {
    let (mut v, mut nv, mut two, mut n2, mut lng, mut nl, mut far) = (0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0f64); let lev = 73.7;
    for (_, w) in e { let base = w[..800].iter().map(|x| x.0).sum::<f64>() / 800.0; let mut l = Loop::default(); let i: Vec<f64> = w.iter().map(|x| x.0 - base).collect(); let o: Vec<f64> = i.iter().map(|x| l.step(p, *x)).collect(); if o.iter().any(|x| !x.is_finite() || x.abs() > 1e4) { return [1e6; 5]; }
        for k in (0..w.len() - 20).step_by(20) { let d = (k..k + 20).map(|k| w[k].1 - o[k]).sum::<f64>() / 20.0; v += d * d; nv += 1.0; }
        let a = load(&o, &i, 20, c); let b = load(&o, &i, 64, c); let near = |x: f64| { let k = (x / lev).round().clamp(-1.0, 2.0); (x - k * lev, k) }; let mut run = 0; let mut last = 9.0;
        let mut act = 0usize; for k in (204..w.len() - 100).step_by(4) { let (d, m) = near(a[k]); if (i[k] - i[k - 200]).abs() > 8.0 { act = k; } if act > 0 && k < act + 600 { two += d.abs().min(40.0).powi(2); n2 += 1.0; } if m == last && d.abs() < 30.0 { run += 1; } else { run = 0; last = m; }
            if run > 80 { let q = b[k - 160] - m * lev; lng += q * q; nl += 1.0; far = far.max(q.abs()); } } }
    [(v / nv).sqrt(), (two / n2).sqrt(), (lng / f64::max(nl, 1.0)).sqrt(), far, nl]
}
fn main() {
    let a: Vec<String> = std::env::args().collect();
    if a[1] == "fit" { let mut e = vec![]; for r in &a[3..] { let (v, _) = fit::read(&std::fs::read(r).unwrap()); let w = events(&v); println!("{} {} events", r, w.len()); e.extend(w.into_iter().take(30)); }
        let secs: u64 = a[2].parse().unwrap(); let zero: f64 = { let (mut s, mut n) = (0.0, 0.0); for (_, w) in &e { for c in w.chunks_exact(20) { let m = c.iter().map(|x| x.1).sum::<f64>() / 20.0; s += m * m; n += 1.0; } } (s / n as f64).sqrt() }; println!("OUT+ itself {zero:.3} mV rms, in 50 us");
        let hs: Vec<_> = (0..4u64).map(|th| { let e = e.clone(); std::thread::spawn(move || { let mut s = 0x9E3779B97F4A7C15u64.wrapping_mul(th + 1); let mut r = move || { s ^= s << 13; s ^= s >> 7; s ^= s << 17; (s >> 11) as f64 / (1u64 << 53) as f64 };
            let at = |w: &[f64]| -> P { std::array::from_fn(|i| (LO[i].ln() + (HI[i] / LO[i]).ln() * w[i].clamp(0.0, 1.0)).exp()) }; let np = 28; let mut w: Vec<Vec<f64>> = (0..np).map(|_| (0..7).map(|_| r()).collect()).collect(); let mut c: Vec<f64> = w.iter().map(|x| cost(&at(x), &e)).collect(); let t = std::time::Instant::now();
            while t.elapsed().as_secs() < secs { for i in 0..np { let b = (0..np).min_by(|x, y| c[*x].total_cmp(&c[*y])).unwrap(); let (x, y) = ((r() * np as f64) as usize, (r() * np as f64) as usize); let g = 0.4 + 0.5 * r(); let z: Vec<f64> = (0..7).map(|k| if r() < 0.85 { w[i][k] + 0.6 * g * (w[b][k] - w[i][k]) + g * (w[x][k] - w[y][k]) } else { w[i][k] }).collect(); let v = cost(&at(&z), &e); if v < c[i] { c[i] = v; w[i] = z; } } }
            let b = (0..np).min_by(|x, y| c[*x].total_cmp(&c[*y])).unwrap(); (c[b], at(&w[b])) }) }).collect();
        let mut r: Vec<_> = hs.into_iter().map(|h| h.join().unwrap()).collect(); r.sort_by(|a, b| a.0.total_cmp(&b.0)); for (c, p) in r { println!("{c:.4} mV rms: {p:.4?}"); } return; }
    if a[1] == "score" { let c: f64 = a[3].parse().unwrap(); let p: P = std::array::from_fn(|i| a[4 + i].parse().unwrap()); let (v, _) = fit::read(&std::fs::read(&a[2]).unwrap()); let e = events(&v); println!("{} events {:.3?}", e.len(), score(&p, c, &e)); return; }
    if a[1] == "fit2" { // <secs> <weight of the two levels> <record>..
        let wt: f64 = a[3].parse().unwrap(); let secs: u64 = a[2].parse().unwrap(); let mut e = vec![]; for r in &a[4..] { let (v, _) = fit::read(&std::fs::read(r).unwrap()); e.extend(events(&v).into_iter().take(16)); }
        let lo = [LO[0], LO[1], LO[2], LO[3], LO[4], LO[5], 0.2019, 43.92]; let hi = [HI[0], HI[1], HI[2], HI[3], HI[4], HI[5], 0.2021, 43.94];
        let hs: Vec<_> = (0..4u64).map(|th| { let e = e.clone(); std::thread::spawn(move || { let mut s = 0x9E3779B97F4A7C15u64.wrapping_mul(th + 11); let mut r = move || { s ^= s << 13; s ^= s >> 7; s ^= s << 17; (s >> 11) as f64 / (1u64 << 53) as f64 };
            let at = |w: &[f64]| -> [f64; 8] { std::array::from_fn(|i| (f64::ln(lo[i]) + f64::ln(hi[i] / lo[i]) * w[i].clamp(0.0, 1.0)).exp()) }; let co = |w: &[f64]| { let x = at(w); let p: P = std::array::from_fn(|i| x[i]); let s = score(&p, x[7], &e); (s[0] / 0.19).powi(2) + wt * ((s[1] / 8.0).powi(2) + 0.1 * (s[2] / 2.0).powi(2)) };
            let np = 30; let mut w: Vec<Vec<f64>> = (0..np).map(|_| (0..8).map(|_| r()).collect()).collect(); let mut c: Vec<f64> = w.iter().map(|x| co(x)).collect(); let t = std::time::Instant::now();
            while t.elapsed().as_secs() < secs { for i in 0..np { let b = (0..np).min_by(|x, y| c[*x].total_cmp(&c[*y])).unwrap(); let (x, y) = ((r() * np as f64) as usize, (r() * np as f64) as usize); let g = 0.4 + 0.5 * r(); let z: Vec<f64> = (0..8).map(|k| if r() < 0.85 { w[i][k] + 0.6 * g * (w[b][k] - w[i][k]) + g * (w[x][k] - w[y][k]) } else { w[i][k] }).collect(); let v = co(&z); if v < c[i] { c[i] = v; w[i] = z; } } }
            let b = (0..np).min_by(|x, y| c[*x].total_cmp(&c[*y])).unwrap(); let x = at(&w[b]); let p: P = std::array::from_fn(|i| x[i]); (c[b], x, score(&p, x[7], &e)) }) }).collect();
        let mut r: Vec<_> = hs.into_iter().map(|h| h.join().unwrap()).collect(); r.sort_by(|a, b| a.0.total_cmp(&b.0)); for (c, p, s) in r { println!("{c:.4}: {p:.4?} score {s:.3?}"); } return; }
    // show <record> <from> <to> <out> [params..]: t ms, uA, OUT+ of the model, OUT+ read less f, load at 50, 100, 200, 400 us; f64
    let (v, _) = fit::read(&std::fs::read(&a[2]).unwrap()); let t0 = v[0].t; let (x, y): (f64, f64) = (a[3].parse().unwrap(), a[4].parse().unwrap());
    let p: P = if a.len() > 6 { std::array::from_fn(|i| a[6 + i].parse().unwrap()) } else { [6.05, 33.5, 0.4755, 0.0752, 0.007, 1631.0, 0.18] }; let c: f64 = a.get(13).map_or(48.0, |x| x.parse().unwrap());
    let w: Vec<&Point> = v.iter().filter(|q| { let t = (q.t - t0) as f64 / 4e5; t >= x && t < y }).collect(); let n0 = 1500; let i0 = w[..n0].iter().map(|p| p.amps * 1e6).sum::<f64>() / n0 as f64; let u0 = w[..n0].iter().map(|p| p.volts * 1e3 - f(p.amps * 1e6)).sum::<f64>() / n0 as f64;
    let mut l = Loop::default(); let o: Vec<f64> = w.iter().map(|q| l.step(&p, q.amps * 1e6 - i0)).collect(); let i: Vec<f64> = w.iter().map(|q| q.amps * 1e6).collect(); let ls: Vec<Vec<f64>> = [10usize, 20, 40, 80].iter().map(|h| load(&o, &i, *h, c)).collect();
    let mut out = vec![]; for k in 200..w.len() - 200 { let i = w[k].amps * 1e6; let mut r = vec![(w[k].t - t0) as f64 / 400.0, i, o[k], w[k].volts * 1e3 - f(i) - u0]; for l in &ls { r.push(l[k]); } for z in r { out.extend_from_slice(&z.to_le_bytes()); } }
    std::fs::write(&a[5], out).unwrap();
}
