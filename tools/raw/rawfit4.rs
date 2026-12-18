// rawfit4: rawfit2 (firmware model form, every 1 ms bin of raw captures) with
//   - one free level per capture file (the board's own draw drifts between captures; the first file is the reference),
//   - branches that can be held at given sizes (FIX), so only the slow ones are fitted from data 1 s and more after a move,
//   - up and down sizes always apart (the firmware picks by the direction the branch moves).
//   I = S(V) [hat on table points] + off[file] + sum_k nf_k(up|down) * d(v_k)/dt,  v_k follows curve(V) with tau_k (CapLogic.h)
// rawfit4 <pts.txt> <out prefix> <ms.csv>...
//   env GAPS="s,s": seconds with the output off between one capture and the next (branch state is carried over)
//   env PRED=<n>: the last n files are not fitted, only predicted (their level is still free)
//   env PLAY="k,k": these branches follow OUT+ through a play of +-PLAYW mV (default 3000): hysteresis
//   env CURVE=<x>: the V^2 part of the branch voltage, times x (1 = the firmware's 0.03 per volt)
//   env CDV=1 adds C x dV/dt as an unknown (for fits that start right after a move)
//   env TAUS="0.02,0.06,0.2,0.6,2,6,12,30"  FIX="k:up:down,..." (branch index, nF)  QMIN=<ms after a move, default 1000>
// Huber IRLS. Std only.
use std::fs;
use std::io::{BufWriter, Write};

fn curve(uv: f64) -> f64 { uv + uv * uv / 33554432.0 * *CK.get_or_init(|| std::env::var("CURVE").ok().map(|s| s.parse().unwrap()).unwrap_or(1.0)) }
static CK: std::sync::OnceLock<f64> = std::sync::OnceLock::new();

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

struct Cfg { taus: Vec<f64>, pts: Vec<f64>, fix: Vec<Option<(f64, f64)>>, col: Vec<usize>, nfile: usize, qmin: usize, ccol: Option<usize>, gaps: Vec<f64>, play: Vec<bool>, playw: f64 }

// f(k, row, y less the held branches, held part, ok)
fn rows(c: &Cfg, fi: usize, y: &mut Vec<f64>, v: &[f64], i: &[f64], rg: &[u8], mut f: impl FnMut(usize, &[(usize, f64)], f64, f64, bool)) {
    let np = c.pts.len();
    let nb = c.taus.len();
    let n = v.len();
    // the branches keep their state from capture to capture: the output is off in between (OUT+ about 80 mV) for gap[fi] s
    let v0 = v.iter().cloned().find(|x| x.is_finite()).unwrap_or(0.0) * 1000.0;
    if y.is_empty() { *y = (0..nb).map(|_| curve(v0)).collect(); } else {
        let g = c.gaps.get(fi - 1).cloned().unwrap_or(60.0);
        for q in 0..nb { y[q] += (curve(v0) - y[q]) * (1.0 - (-g / c.taus[q]).exp()); }
    }
    let a: Vec<f64> = c.taus.iter().map(|t| 1.0 - (-0.001 / t).exp()).collect();
    let mut quiet = 0usize;
    let mut pl = v0;
    let mut row: Vec<(usize, f64)> = Vec::with_capacity(4 + nb);
    let mut lastv = v0 / 1000.0;
    for k in 0..n {
        let vk = if v[k].is_finite() { v[k] } else { lastv };
        lastv = vk;
        let uv = vk * 1000.0;
        if (v[(k + 1).min(n - 1)] - v[k.saturating_sub(1)]).abs() > 0.5 { quiet = 0; } else { quiet += 1; }
        row.clear();
        let ps = &c.pts;
        if vk <= ps[0] { row.push((0, 1.0)); } else if vk >= ps[np - 1] { row.push((np - 1, 1.0)); } else {
            let j = ps.windows(2).position(|w| vk <= w[1]).unwrap();
            let u = (vk - ps[j]) / (ps[j + 1] - ps[j]);
            row.push((j, 1.0 - u)); row.push((j + 1, u));
        }
        if fi > 0 { row.push((np + fi - 1, 1.0)); }
        pl = pl.max(uv - c.playw).min(uv + c.playw);
        let mut held = 0.0;
        for q in 0..nb {
            let d = (curve(if c.play[q] { pl } else { uv }) - y[q]) * a[q];
            y[q] += d;
            let up = d >= 0.0;
            match c.fix[q] {
                Some((fu, fd)) => held += d / 1000.0 * if up { fu } else { fd },
                None => row.push((c.col[q] + if up { 0 } else { 1 }, d / 1000.0)), // uV per ms x nF = pA -> nA
            }
        }
        if let Some(cc) = c.ccol {
            let (p, q) = (v[k.saturating_sub(1)], v[(k + 1).min(n - 1)]);
            if p.is_finite() && q.is_finite() { row.push((cc, (q - p) / 2.0)); } // mV per ms x uF = uA... : uV/ms x nF = pA; mV/ms x nF = nA
        }
        let ok = i[k].is_finite() && rg[k] == 0 && quiet > c.qmin && vk > 300.0 && !(vk > 3265.0 && vk < 3335.0);
        f(k, &row, i[k] - held, held, ok);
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
    let taus: Vec<f64> = std::env::var("TAUS").unwrap_or("0.02,0.06,0.2,0.6,2,6,12,30".into()).split(',').map(|s| s.parse().unwrap()).collect();
    let mut fix: Vec<Option<(f64, f64)>> = vec![None; taus.len()];
    if let Ok(s) = std::env::var("FIX") { for t in s.split(',').filter(|t| !t.is_empty()) { let p: Vec<f64> = t.split(':').map(|x| x.parse().unwrap()).collect(); fix[p[0] as usize] = Some((p[1], p[2])); } }
    let nfile = a.len() - 3;
    let np = pts.len();
    let mut col = vec![0usize; taus.len()];
    let mut m = np + nfile - 1;
    for q in 0..taus.len() { if fix[q].is_none() { col[q] = m; m += 2; } }
    let ccol = if std::env::var("CDV").is_ok() { m += 1; Some(m - 1) } else { None };
    let mut play = vec![false; taus.len()];
    if let Ok(s) = std::env::var("PLAY") { for t in s.split(',').filter(|t| !t.is_empty()) { play[t.parse::<usize>().unwrap()] = true; } }
    let playw: f64 = std::env::var("PLAYW").ok().map(|s| s.parse().unwrap()).unwrap_or(3000.0) * 1000.0;
    let gaps: Vec<f64> = std::env::var("GAPS").map(|s| s.split(',').map(|x| x.parse().unwrap()).collect()).unwrap_or_default();
    let qmin: usize = std::env::var("QMIN").ok().map(|s| s.parse().unwrap()).unwrap_or(1000);
    let c = Cfg { taus, pts, fix, col, nfile, qmin, ccol, gaps, play, playw };
    let data: Vec<_> = a[3..].iter().map(|p| load(p)).collect();
    let npred: usize = std::env::var("PRED").ok().map(|s| s.parse().unwrap()).unwrap_or(0);
    let mut x = vec![0.0; m];
    let npass = if npred > 0 { 8 } else { 4 };
    let mut hub = f64::INFINITY;
    let mut seen = vec![0u64; m];
    for it in 0..npass {
        let mut ata = vec![0.0f64; m * m];
        let mut atb = vec![0.0f64; m];
        let mut res: Vec<f64> = Vec::new();
        let mut st: Vec<f64> = Vec::new();
        for (fi, (v, i, r)) in data.iter().enumerate() {
            rows(&c, fi, &mut st, v, i, r, |_, row, y, _, ok| {
                if !ok { return; }
                let pred = fi + npred >= c.nfile;
                let e = y - row.iter().map(|&(p, w)| w * x[p]).sum::<f64>();
                if !pred { res.push(e.abs()); }
                let w = if e.abs() <= hub { 1.0 } else { hub / e.abs() };
                // a predicted file gives only its own level: its rows count for that column alone
                if pred { let p = np + fi - 1; atb[p] += w * (y - row.iter().filter(|&&(q, _)| q != p).map(|&(q, wq)| wq * x[q]).sum::<f64>()); ata[p * m + p] += w; return; }
                for &(p, wp) in row { if it == 0 { seen[p] += 1; } atb[p] += w * wp * y; for &(q, wq) in row { ata[p * m + q] += w * wp * wq; } }
            });
        }
        x = solve(m, &ata, &atb);
        res.sort_by(|p, q| p.partial_cmp(q).unwrap());
        let med = res[res.len() / 2];
        hub = 1.5 * med / 0.6745;
        println!("pass {}: {} rows, median |resid| before {:.1} nA", it, res.len(), med);
    }
    if let Some(cc) = c.ccol { println!("  C {:.0} nF", x[cc]); }
    for fi in 1..c.nfile { println!("  file {} level {:+.1} nA against file 0", fi, x[np + fi - 1]); }
    let mut nff = BufWriter::new(fs::File::create(format!("{}.nf.txt", a[2])).unwrap());
    for q in 0..c.taus.len() {
        let (u, d, h) = match c.fix[q] { Some((u, d)) => (u, d, "held"), None => (x[c.col[q]], x[c.col[q] + 1], "fit ") };
        println!("  tau {:6.2} s {} {}  nf up {:+8.0}  down {:+8.0} nF", c.taus[q], if c.play[q] { "play" } else { "    " }, h, u, d);
        writeln!(nff, "{} 1 {:.0} {:.0}", c.taus[q], u, d).unwrap();
    }
    let mut tf = BufWriter::new(fs::File::create(format!("{}.table.txt", a[2])).unwrap());
    for p in 0..np { writeln!(tf, "{} {:.1} {}", c.pts[p], x[p], seen[p]).unwrap(); }
    let mut st: Vec<f64> = Vec::new();
    for (di, (v, i, r)) in data.iter().enumerate() {
        let mut o = BufWriter::new(fs::File::create(format!("{}.resid{}.csv", a[2], di)).unwrap());
        writeln!(o, "t_ms,mV,raw_nA,model_nA,resid_nA,used,soak_nA").unwrap();
        let (mut s2, mut sn) = (0.0, 0u64);
        rows(&c, di, &mut st, v, i, r, |k, row, y, held, ok| {
            let lvl: f64 = row.iter().filter(|&&(p, _)| p < np + c.nfile - 1).map(|&(p, w)| w * x[p]).sum();
            let md: f64 = row.iter().map(|&(p, w)| w * x[p]).sum::<f64>() + held;
            let raw = y + held;
            if ok { s2 += (raw - md).powi(2); sn += 1; }
            writeln!(o, "{},{:.3},{:.1},{:.1},{:.1},{},{:.1}", k, v[k], raw, md, raw - md, ok as u8, md - lvl).unwrap();
        });
        println!("file {}: rms resid per 1 ms {:.1} nA over {} ms", di, (s2 / sn.max(1) as f64).sqrt(), sn);
    }
}
