//! Nothing connected: OUT+ as read = level + charge / C + k * current, for each step of the set voltage. lcfit <record> [ms before] [ms behind]
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
pub fn read(d: &[u8]) -> (Vec<Point>, Vec<u64>) {
    let (mut de, mut p, mut o, mut v, mut m) = (Decoder::new(), Pairer::default(), vec![], Vec::new(), vec![]);
    p.plain = true;
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { if f.hdr.move_at != 0 { m.push((p.data_time(&f.hdr) + (f.hdr.move_at & 0x7fff) as u64 * 4) / 10); } p.push_frame(&f, &mut o); v.append(&mut o); } }
    p.flush(&mut o); v.append(&mut o); (v, m)
}
fn solve(m: &mut Vec<Vec<f64>>) -> Vec<f64> {
    let n = m.len();
    for i in 0..n { let p = (i..n).max_by(|&a, &b| m[a][i].abs().total_cmp(&m[b][i].abs())).unwrap(); m.swap(i, p); let r = m[i].clone(); for k in 0..n { if k != i { let f = m[k][i] / r[i]; for j in 0..=n { m[k][j] -= f * r[j]; } } } }
    (0..n).map(|i| m[i][n] / m[i][i]).collect()
}
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (v, mv) = read(&std::fs::read(&a[1]).unwrap());
    let (b, e): (f64, f64) = (a.get(2).map_or(20.0, |x| x.parse().unwrap()), a.get(3).map_or(60.0, |x| x.parse().unwrap()));
    let mut tot = vec![vec![0.0; 3]; 2];
    for t in mv {
        let k = v.partition_point(|p| p.t < t);
        let (i, j) = (k.saturating_sub((b * 400.0) as usize), (k + (e * 400.0) as usize).min(v.len()));
        if v[i..j].iter().any(|p| p.range != 0) { println!("{:8.4} s not in LOW", t as f64 / 4e5); continue; }
        // Unknowns: level, 1/C, leak (charge of a zero offset), k.
        let run = |lag: i64, with: bool| {
            let mut m = vec![vec![0.0; 5]; 4]; let mut q = 0.0; let mut rows = vec![];
            for n in i..j { q += v[n].amps * 2.5e-6; let c = if with { v[(n as i64 - lag) as usize].amps } else { 0.0 }; rows.push(([1.0, q * 1e6, (n - i) as f64 / 4e4, c * 1e6], (v[n].volts - v[i].volts) * 1e3)); }
            for (x, y) in &rows { for r in 0..4 { for s in 0..4 { m[r][s] += x[r] * x[s]; } m[r][4] += x[r] * y; } }
            if !with { m[3][3] = 1.0; }
            let s = solve(&mut m); let e: f64 = rows.iter().map(|(x, y)| (y - (0..4).map(|k| x[k] * s[k]).sum::<f64>()).powi(2)).sum::<f64>() / rows.len() as f64; (s, e.sqrt(), rows.len())
        };
        let (s, e1, n) = run(0, true); let (z, e0, _) = run(0, false);
        // How sure: noise over what the current adds.
        let best = (-40..=40).step_by(4).map(|l| (l, run(l, true).1)).min_by(|a, b| a.1.total_cmp(&b.1)).unwrap();
        let dv = v[j - 1].volts - v[i].volts; let hi = v[i..j].iter().map(|p| p.amps * 1e6).fold((f64::MAX, f64::MIN), |q, x| (q.0.min(x), q.1.max(x)));
        println!("{:8.4} s {:+6.1} mV, single {:6.1} to {:6.1} uA: C {:5.2} uF k {:5.1} ohm, left {:.4} mV rms; without k: C {:5.2} left {:.4}; best at {} points  n {n}", t as f64 / 4e5, dv * 1e3, hi.0, hi.1, 1e3 / s[1] , s[3] * 1e3, e1, 1e3 / z[1], e0, best.0);
        tot[0][0] += 1e3 / s[1]; tot[0][1] += s[3] * 1e3; tot[0][2] += 1.0;
    }
    println!("over {} steps: C {:.2} uF, k {:.2} ohm", tot[0][2], tot[0][0] / tot[0][2], tot[0][1] / tot[0][2]);
}
