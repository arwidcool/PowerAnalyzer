// rawfit2: fit the board's own LOW draw in the FIRMWARE's model form, on every 1 ms bin of raw captures
// (rawdec .ms.csv with board gain, no table, no capacitor term).
//   I = S(V) [hat on table points] + sum_k nf_k * d(v_k)/dt
//   v_k follows u = curve(V) (straight, k < NS) or curve(play(V)) (play, +-3 V), tau_k   (CapLogic.h)
// Huber IRLS. rawfit2 <pts.txt> <out prefix> <ms.csv>...   env TAUS="0.02,0.06,..." NS=<straight count>
use std::fs;
use std::io::{BufWriter, Write};

fn curve(uv: f64) -> f64 { uv + uv * uv / 33554432.0 }

fn load(p: &str) -> (Vec<f64>, Vec<f64>, Vec<u8>) {
    let (mut v, mut i, mut r) = (vec![], vec![], vec![]);
    for l in fs::read_to_string(p).unwrap().lines().skip(1) {
        let c: Vec<&str> = l.split(',').collect();
        v.push(c[1].parse::<f64>().unwrap_or(f64::NAN));
        r.push(c[2].parse::<u8>().unwrap_or(9));
        i.push(if c[4].is_empty() { f64::NAN } else { c[4].parse::<f64>().unwrap_or(f64::NAN) });
    }
    (v, i, r)
}

struct Cfg { taus: Vec<f64>, ns: usize, pts: Vec<f64> }

fn rows(c: &Cfg, v: &[f64], i: &[f64], rg: &[u8], mut f: impl FnMut(usize, &[f64], f64, bool)) {
    let np = c.pts.len();
    let nb = c.taus.len();
    let n = v.len();
    let v0 = v.iter().cloned().find(|x| x.is_finite()).unwrap_or(0.0) * 1000.0;
    let mut play = v0;
    let mut y: Vec<f64> = (0..nb).map(|k| if k < c.ns { curve(v0) } else { curve(play) }).collect();
    let mut quiet = 0usize;
    let split = std::env::var("SPLIT").is_ok();
    let mut row = vec![0.0; np + nb * if split { 2 } else { 1 }];
    let mut lastv = v0 / 1000.0;
    for k in 0..n {
        let vk = if v[k].is_finite() { v[k] } else { lastv };
        lastv = vk;
        let uv = vk * 1000.0;
        play = play.max(uv - 3e6).min(uv + 3e6);
        if (v[(k + 1).min(n - 1)] - v[k.saturating_sub(1)]).abs() > 0.5 { quiet = 0; } else { quiet += 1; }
        for x in row.iter_mut() { *x = 0.0; }
        let ps = &c.pts;
        if vk <= ps[0] { row[0] = 1.0; } else if vk >= ps[np - 1] { row[np - 1] = 1.0; } else {
            let j = ps.windows(2).position(|w| vk <= w[1]).unwrap();
            let u = (vk - ps[j]) / (ps[j + 1] - ps[j]);
            row[j] = 1.0 - u; row[j + 1] = u;
        }
        for q in 0..nb {
            let x = if q < c.ns { curve(uv) } else { curve(play) };
            let a = 1.0 - (-0.001 / c.taus[q]).exp();
            let d = (x - y[q]) * a;
            y[q] += d;
            if split { if d >= 0.0 { row[np + 2 * q] = d / 1000.0; } else { row[np + 2 * q + 1] = d / 1000.0; } } else { row[np + q] = d / 1000.0; } // uV per ms x nF = pA -> /1000 nA
        }
        let ok = i[k].is_finite() && rg[k] == 0 && quiet > 20 && !(vk > 3265.0 && vk < 3335.0);
        f(k, &row, i[k], ok);
    }
}

fn solve(m: usize, ata: &[f64], atb: &[f64]) -> Vec<f64> {
    let mut a = ata.to_vec();
    let mut x = atb.to_vec();
    for p in 0..m { a[p * m + p] += 1e-9 * (1.0 + a[p * m + p]); }
    for c in 0..m {
        let piv = (c..m).max_by(|&p, &q| a[p * m + c].abs().partial_cmp(&a[q * m + c].abs()).unwrap()).unwrap();
        if piv != c { for q in 0..m { a.swap(c * m + q, piv * m + q); } x.swap(c, piv); }
        let d = a[c * m + c];
        for q in 0..m { a[c * m + q] /= d; } x[c] /= d;
        for p in 0..m { if p != c { let f = a[p * m + c]; if f != 0.0 { for q in 0..m { a[p * m + q] -= f * a[c * m + q]; } x[p] -= f * x[c]; } } }
    }
    x
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let pts: Vec<f64> = fs::read_to_string(&a[1]).unwrap().lines().filter_map(|l| l.split_whitespace().next()?.parse().ok()).collect();
    let taus: Vec<f64> = std::env::var("TAUS").unwrap_or("0.02,0.06,0.2,0.6,2,6,20,60,0.02,0.06,0.2,0.6".into()).split(',').map(|s| s.parse().unwrap()).collect();
    let ns: usize = std::env::var("NS").ok().map(|s| s.parse().unwrap()).unwrap_or(8);
    let c = Cfg { taus, ns, pts };
    let sp = if std::env::var("SPLIT").is_ok() { 2 } else { 1 };
    let m = c.pts.len() + c.taus.len() * sp;
    let data: Vec<_> = a[3..].iter().map(|p| load(p)).collect();
    let mut x = vec![0.0; m];
    let mut hub = f64::INFINITY;
    for it in 0..4 {
        let mut ata = vec![0.0f64; m * m];
        let mut atb = vec![0.0f64; m];
        let mut res: Vec<f64> = Vec::new();
        for (v, i, r) in &data {
            rows(&c, v, i, r, |_, row, y, ok| {
                if !ok { return; }
                let e = y - row.iter().zip(x.iter()).map(|(p, q)| p * q).sum::<f64>();
                res.push(e.abs());
                let w = if e.abs() <= hub { 1.0 } else { hub / e.abs() };
                for p in 0..m { if row[p] == 0.0 { continue; } atb[p] += w * row[p] * y; for q in 0..m { ata[p * m + q] += w * row[p] * row[q]; } }
            });
        }
        x = solve(m, &ata, &atb);
        res.sort_by(|p, q| p.partial_cmp(q).unwrap());
        let med = res[res.len() / 2];
        hub = 1.5 * med / 0.6745;
        println!("pass {}: {} rows, median |resid| before {:.1} nA", it, res.len(), med);
    }
    let np = c.pts.len();
    for q in 0..c.taus.len() { if sp == 2 { println!("  {} tau {:6.2} s  nf up {:+8.0}  down {:+8.0} nF", if q < c.ns { "straight" } else { "play    " }, c.taus[q], x[np + 2 * q], x[np + 2 * q + 1]); } else { println!("  {} tau {:6.2} s  nf {:+8.0} nF", if q < c.ns { "straight" } else { "play    " }, c.taus[q], x[np + q]); } }
    let mut tf = BufWriter::new(fs::File::create(format!("{}.table.txt", a[2])).unwrap());
    for p in 0..np { writeln!(tf, "{} {:.1}", c.pts[p], x[p]).unwrap(); }
    let mut nff = BufWriter::new(fs::File::create(format!("{}.nf.txt", a[2])).unwrap());
    for q in 0..c.taus.len() { if sp == 2 { writeln!(nff, "{} {} {:.0} {:.0}", c.taus[q], (q < c.ns) as u8, x[np + 2 * q], x[np + 2 * q + 1]).unwrap(); } else { writeln!(nff, "{} {} {:.0}", c.taus[q], (q < c.ns) as u8, x[np + q]).unwrap(); } }
    for (di, (v, i, r)) in data.iter().enumerate() {
        let mut o = BufWriter::new(fs::File::create(format!("{}.resid{}.csv", a[2], di)).unwrap());
        writeln!(o, "t_ms,mV,raw_nA,model_nA,resid_nA,used").unwrap();
        let (mut s2, mut sn) = (0.0, 0u64);
        rows(&c, v, i, r, |k, row, y, ok| {
            let md: f64 = row.iter().zip(x.iter()).map(|(p, q)| p * q).sum();
            if ok { s2 += (y - md).powi(2); sn += 1; }
            writeln!(o, "{},{:.3},{:.1},{:.1},{:.1},{}", k, v[k], y, md, y - md, ok as u8).unwrap();
        });
        println!("file {}: rms resid per 1 ms {:.1} nA over {} ms", di, (s2 / sn.max(1) as f64).sqrt(), sn);
    }
}
