// rawfit3: soak shape only. Each held stretch (between moves) gets its own free offset, so the level is free
// (the board learns it live) and the branches fit only the shape of the draw inside each dwell.
//   I = off[seg] + sum_k nf_k(up|down) * d(v_k)/dt,  v_k follows curve(V) (straight) or curve(play(V)) (play, +-3 V)
// rawfit3 <out prefix> <ms.csv>...   env TAUS, NS, MINSEG (s, default 8): segments shorter are dropped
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
struct Cfg { taus: Vec<f64>, ns: usize }
// f(k, seg (usize::MAX = none), branch row (2*nb), y, ok)
fn rows(c: &Cfg, v: &[f64], i: &[f64], rg: &[u8], minseg: usize, mut f: impl FnMut(usize, usize, &[f64], f64, bool)) -> usize {
    let nb = c.taus.len();
    let n = v.len();
    // segment of each ms: runs of quiet
    let mut seg = vec![usize::MAX; n];
    let mut ns = 0usize;
    let mut k = 0;
    while k < n {
        let mv = |k: usize| (v[(k + 1).min(n - 1)] - v[k.saturating_sub(1)]).abs() > 0.5 || !v[k].is_finite();
        if mv(k) { k += 1; continue; }
        let s = k;
        while k < n && !mv(k) { k += 1; }
        if k - s >= minseg { for q in s..k { seg[q] = ns; } ns += 1; }
    }
    let v0 = v.iter().cloned().find(|x| x.is_finite()).unwrap_or(0.0) * 1000.0;
    let mut play = v0;
    let mut y: Vec<f64> = (0..nb).map(|_| curve(v0)).collect();
    let mut row = vec![0.0; 2 * nb];
    let mut lastv = v0 / 1000.0;
    let mut since = 0usize;
    for k in 0..n {
        let vk = if v[k].is_finite() { v[k] } else { lastv };
        lastv = vk;
        let uv = vk * 1000.0;
        play = play.max(uv - 3e6).min(uv + 3e6);
        since = if seg[k] == usize::MAX { 0 } else { since + 1 };
        for q in 0..nb {
            let x = if q < c.ns { curve(uv) } else { curve(play) };
            let a = 1.0 - (-0.001 / c.taus[q]).exp();
            let d = (x - y[q]) * a;
            y[q] += d;
            let tie = std::env::var("NOSPLIT").is_ok();
            row[2 * q] = if d >= 0.0 || tie { d / 1000.0 } else { 0.0 };
            row[2 * q + 1] = if d < 0.0 && !tie { d / 1000.0 } else { 0.0 };
        }
        let ok = seg[k] != usize::MAX && since > 20 && i[k].is_finite() && rg[k] == 0 && !(vk > 3265.0 && vk < 3335.0);
        f(k, seg[k], &row, i[k], ok);
    }
    ns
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
    let taus: Vec<f64> = std::env::var("TAUS").unwrap().split(',').map(|s| s.parse().unwrap()).collect();
    let nsb: usize = std::env::var("NS").ok().map(|s| s.parse().unwrap()).unwrap_or(taus.len());
    let minseg: usize = std::env::var("MINSEG").ok().map(|s| s.parse::<f64>().unwrap()).map(|s| (s * 1000.0) as usize).unwrap_or(8000);
    let c = Cfg { taus, ns: nsb };
    let nb = c.taus.len();
    let data: Vec<_> = a[2..].iter().map(|p| load(p)).collect();
    let nseg: Vec<usize> = data.iter().map(|(v, i, r)| rows(&c, v, i, r, minseg, |_, _, _, _, _| {})).collect();
    let base: Vec<usize> = nseg.iter().scan(0, |s, &x| { let b = *s; *s += x; Some(b) }).collect();
    let tseg: usize = nseg.iter().sum();
    let m = tseg + 2 * nb;
    println!("{} segments, {} unknowns", tseg, m);
    let mut x = vec![0.0; m];
    let mut hub = f64::INFINITY;
    for it in 0..4 {
        let mut ata = vec![0.0f64; m * m];
        let mut atb = vec![0.0f64; m];
        let mut res: Vec<f64> = Vec::new();
        for (di, (v, i, r)) in data.iter().enumerate() {
            rows(&c, v, i, r, minseg, |_, s, row, y, ok| {
                if !ok { return; }
                let mut idx: Vec<(usize, f64)> = vec![(base[di] + s, 1.0)];
                for q in 0..2 * nb { if row[q] != 0.0 { idx.push((tseg + q, row[q])); } }
                let e = y - idx.iter().map(|&(p, w)| w * x[p]).sum::<f64>();
                res.push(e.abs());
                let w = if e.abs() <= hub { 1.0 } else { hub / e.abs() };
                for &(p, rp) in &idx { atb[p] += w * rp * y; for &(q, rq) in &idx { ata[p * m + q] += w * rp * rq; } }
            });
        }
        x = solve(m, &ata, &atb);
        res.sort_by(|p, q| p.partial_cmp(q).unwrap());
        let med = res[res.len() / 2];
        hub = 1.5 * med / 0.6745;
        println!("pass {}: {} rows, median |resid| {:.1} nA", it, res.len(), med);
    }
    let mut nff = BufWriter::new(fs::File::create(format!("{}.nf.txt", a[1])).unwrap());
    for q in 0..nb {
        println!("  {} tau {:7.2} s  nf up {:+8.0}  down {:+8.0} nF", if q < c.ns { "straight" } else { "play    " }, c.taus[q], x[tseg + 2 * q], x[tseg + 2 * q + 1]);
        writeln!(nff, "{} {} {:.0} {:.0}", c.taus[q], (q < c.ns) as u8, x[tseg + 2 * q], x[tseg + 2 * q + 1]).unwrap();
    }
    // residual by time since the segment start, per file: 0.02-1, 1-3, 3-6, 6-10, 10-20, 20-47 s (mean and rms of 1 s means)
    let edges = [20usize, 1000, 3000, 6000, 10000, 20000, 47000];
    for (di, (v, i, r)) in data.iter().enumerate() {
        let mut o = BufWriter::new(fs::File::create(format!("{}.resid{}.csv", a[1], di)).unwrap());
        writeln!(o, "t_ms,mV,raw_nA,model_nA,resid_nA,seg,used").unwrap();
        let mut acc = vec![(0.0f64, 0.0f64, 0u64); edges.len() - 1];
        let (mut lastseg, mut since) = (usize::MAX, 0usize);
        rows(&c, v, i, r, minseg, |k, s, row, y, ok| {
            if s != lastseg { since = 0; lastseg = s; } else { since += 1; }
            if s == usize::MAX { return; }
            let md = x[base[di] + s] + (0..2 * nb).map(|q| row[q] * x[tseg + q]).sum::<f64>();
            writeln!(o, "{},{:.3},{:.1},{:.1},{:.1},{},{}", k, v[k], y, md, y - md, s, ok as u8).unwrap();
            if ok { for b in 0..edges.len() - 1 { if since >= edges[b] && since < edges[b + 1] { acc[b].0 += (y - md).abs(); acc[b].2 += 1; } } }
        });
        print!("file {} mean |resid| per ms by time in dwell:", di);
        for b in 0..edges.len() - 1 { print!(" {}-{}s {:.0}", edges[b] as f64 / 1000.0, edges[b + 1] as f64 / 1000.0, acc[b].0 / acc[b].2.max(1) as f64); }
        println!();
    }
}
