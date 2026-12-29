//! UART messages at 9600 baud, 8N1, in a record: the bytes read off the load alone, the load those bits must give, and how far both curves are from it.
//! lcuart <record> [list] [from s] [to s]. Every value is of single points.
#[path = "lcone.rs"] #[allow(dead_code)] mod one;
use pa_dsp::Point;
const BIT: f64 = 4e5 / 9600.0;
fn main() {
    let a: Vec<String> = std::env::args().collect(); let d = std::fs::read(&a[1]).unwrap(); let list = a.iter().any(|x| x == "list"); let (v, w) = one::both(&d); let t0 = v[0].t;
    let i = |v: &[Point], k: usize| v[k].amps * 1e6; let m8 = |k: usize| w[k - 4..k + 4].iter().map(|p| p.amps * 1e6).sum::<f64>() / 8.0;
    let (mut k, mut n) = (4000, 0); let mut all: Vec<[f64; 12]> = vec![]; let mut texts: std::collections::BTreeMap<String, u32> = Default::default(); let mut tries = 0;
    while k + 14000 < v.len() {
        // From idle for 1 ms to over half a bit's level.
        if !(m8(k) > 75.0 && w[k - 1].range == v[k].range && (k - 400..k - 24).step_by(8).all(|j| m8(j) < 40.0) && v[k - 2000..k + 14000].iter().all(|p| p.ok && p.range == v[k].range)) { k += 1; continue; }
        tries += 1; let s = k as f64; let bit = |s: f64, b: usize| m8((s + (b as f64 + 0.5) * BIT) as usize) < 73.7; let (mut text, mut at, mut end) = (vec![], s, s); let mut bits: Vec<(f64, f64)> = vec![];
        loop { if bit(at, 0) || !bit(at, 9) { break; } let c = (0..8).fold(0u8, |c, b| c | (bit(at, b + 1) as u8) << b); text.push(c); for b in 0..9 { if !bit(at, b) { bits.push((at + b as f64 * BIT, at + (b + 1) as f64 * BIT)); } } end = at + 9.0 * BIT; at += 10.0 * BIT; if at as usize + 600 > v.len() { break; }
            // The next start bit, by its own edge.
            let x = (at - 0.4 * BIT) as usize; match (x..x + (0.9 * BIT) as usize).find(|&j| m8(j) <= 73.7 && m8(j + 1) > 73.7) { Some(j) => at = (at + j as f64 + 1.0) / 2.0, None => break } }
        if text.len() < 4 { k += 400; continue; }
        *texts.entry(String::from_utf8_lossy(&text).escape_debug().to_string()).or_default() += 1; n += 1;
        let (b, e) = (k - 800, (end as usize + 5200).min(v.len())); let top = 147.4; let zero = v[k - 1600..k - 200].iter().map(|p| p.amps * 1e6).sum::<f64>() / 1400.0;
        // Only with nothing going on ahead is the level known.
        let (lo, hi) = v[k - 1600..k - 60].iter().fold((f64::MAX, f64::MIN), |q, p| (q.0.min(p.amps * 1e6), q.1.max(p.amps * 1e6))); if v[k].range == 0 && hi - lo > 9.0 || zero.abs() > 5.0 || !text.starts_with(b"Hello from PowerAnalyzer") { k = end as usize + 400; continue; }
        // The load of the bits over a window of 20 points to each side: what 0.1 ms can show at most.
        let mut truth = vec![zero; e - b]; for x in &bits { for t in x.0 as usize..x.1 as usize { truth[t - b] = zero + top; } } let mut sum = vec![0.0]; for x in &truth { sum.push(sum[sum.len() - 1] + x); } let soft: Vec<f64> = (0..truth.len()).map(|j| { let (p, q) = (j.saturating_sub(14), (j + 15).min(truth.len())); (sum[q] - sum[p]) / (q - p) as f64 }).collect();
        let err = |v: &[Point]| { let (mut s, mut n, mut far) = (0.0, 0.0, 0.0f64); for j in k..end as usize { let d = i(v, j) - soft[j - b]; s += d * d; n += 1.0; far = far.max(d.abs()); } (f64::sqrt(s / n), far) };
        let q = |v: &[Point]| v[b..e].iter().map(|p| p.amps * 1e6 - zero).sum::<f64>() * 2.5e-3; let qt = truth.iter().map(|x| x - zero).sum::<f64>() * 2.5e-3; let ends = |v: &[Point]| v[k..end as usize + 2000].iter().fold((f64::MAX, f64::MIN), |q, p| (q.0.min(p.amps * 1e6), q.1.max(p.amps * 1e6)));
        let ((e0, f0), (e1, f1)) = (err(&v), err(&w)); let (h0, h1) = (ends(&v), ends(&w)); all.push([e0, f0, e1, f1, q(&v), q(&w), qt, h0.0, h0.1, h1.0, h1.1, v[k].range as f64]);
        if list { println!("{:9.4} s {} {:28} now {e0:5.1} (far {f0:5.1}) load {e1:5.1} (far {f1:5.1}) uA; charge {:6.1} {:6.1}, bits {qt:6.1} nC; now {:6.1} to {:6.1}, load {:6.1} to {:6.1}", (v[k].t - t0) as f64 / 4e5, ["LOW", "MID"][v[k].range as usize], String::from_utf8_lossy(&text).escape_debug().to_string(), q(&v), q(&w), h0.0, h0.1, h1.0, h1.1); }
        k = end as usize + 400;
    }
    println!("{}: {tries} starts, {n} messages read, {} of them whole, {} with nothing ahead", a[1].rsplit('/').next().unwrap(), texts.iter().filter(|x| x.0.contains("Hello from PowerAnalyzer")).map(|x| x.1).sum::<u32>(), all.len());
    for r in 0..2 { let g: Vec<_> = all.iter().filter(|x| x[11] == r as f64).collect(); if g.is_empty() { continue; } let c = g.len() as f64; let f = |i: usize| g.iter().map(|x| x[i]).sum::<f64>() / c; let lo = |i: usize| g.iter().map(|x| x[i]).fold(f64::MAX, f64::min); let hi = |i: usize| g.iter().map(|x| x[i]).fold(f64::MIN, f64::max);
        println!("  {} {}: from the load of the bits, rms of a message: now {:.1}, load {:.1} uA; furthest single point now {:.1}, load {:.1}; lowest single point now {:.1}, load {:.1}; highest {:.1}, {:.1}; charge {:.2} -> {:.2} nC (bits {:.2}), largest change of one message {:.2}", ["LOW", "MID"][r], g.len(), f(0), f(2), hi(1), hi(3), lo(7), lo(9), hi(8), hi(10), f(4), f(5), f(6), g.iter().map(|x| (x[5] - x[4]).abs()).fold(0.0, f64::max)); }
}
