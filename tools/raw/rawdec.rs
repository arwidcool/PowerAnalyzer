// rawdec: decode every raw sample of a PowerAnalyzer stream capture (rawcap.py) and report every movement.
// rawdec <cap.bin> <zl.txt> [low_ppm] [low_off_nA] [az_nA] [cap_nF]
//   zl.txt: lines "mV nA" (LOW zero-load table + fine, as the board holds it).
// Writes <cap.bin>.ms.csv (one line per ms: every sample of that ms in mean/min/max), prints the summary,
// every event section (from <cap.bin>.ev) and the largest 1 ms values after each event.
use std::fs;
use std::io::{BufWriter, Write};

const VREF_UV: f64 = 2_500_000.0;
const INA_REF_UV: f64 = 50_080.0;
const LDO_DIV: f64 = 0.153976;
const SPS: f64 = 800_000.0; // aggregate, two channels

fn u16le(b: &[u8], o: usize) -> u16 { u16::from_le_bytes([b[o], b[o + 1]]) }
fn u32le(b: &[u8], o: usize) -> u32 { u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]]) }

struct Ms { vs: f64, vn: u32, is: f64, imin: f64, imax: f64, inn: u32, rng: u8, bad: u32 }

fn main() {
    let a: Vec<String> = std::env::args().collect();
    if a.len() < 3 { eprintln!("rawdec <cap.bin> <zl.txt> [low_ppm] [low_off_nA] [az_nA] [cap_nF]"); std::process::exit(2); }
    let ppm: f64 = a.get(3).map(|s| s.parse().unwrap()).unwrap_or(24357.0);
    let off: f64 = a.get(4).map(|s| s.parse().unwrap()).unwrap_or(128.0);
    let az: f64 = a.get(5).map(|s| s.parse().unwrap()).unwrap_or(0.0);
    let cnf: f64 = a.get(6).map(|s| s.parse().unwrap()).unwrap_or(47000.0);
    let zl: Vec<(f64, f64)> = fs::read_to_string(&a[2]).unwrap().lines()
        .filter_map(|l| { let v: Vec<f64> = l.split_whitespace().filter_map(|x| x.parse().ok()).collect(); if v.len() >= 2 { Some((v[0], v[1])) } else { None } })
        .collect();
    let zero = |mv: f64| -> f64 {
        if zl.is_empty() { return 0.0; }
        if mv <= zl[0].0 { return zl[0].1; }
        for w in zl.windows(2) { if mv <= w[1].0 { return w[0].1 + (w[1].1 - w[0].1) * (mv - w[0].0) / (w[1].0 - w[0].0); } }
        zl[zl.len() - 1].1
    };
    let b = fs::read(&a[1]).unwrap();
    let mut ms: Vec<Ms> = Vec::new();
    let (mut i, mut idx) = (0usize, 0u64); // idx: aggregate sample index (time)
    let (mut frames, mut lost, mut resync, mut nvalid, mut nother, mut seqgap) = (0u64, 0u64, 0u64, 0u64, 0u64, 0u64);
    let mut last_seq: Option<u32> = None;
    let mut gaps: Vec<(f64, u64)> = Vec::new();
    let mut chn = [0u64; 8];
    let ph: Option<(f64, f64)> = std::env::var("PHASE").ok().map(|x| { let q: Vec<f64> = x.split(',').map(|y| y.parse().unwrap()).collect(); (q[0], q[1]) });
    let mut phs = vec![0.0f64; 2048]; let mut phn = vec![0u64; 2048];
    while i + 64 <= b.len() {
        if u32le(&b, i) != 0x3153_4150 { resync += 1; i += 1; continue; }
        let fb = u32le(&b, i + 8) as usize;
        if fb < 64 || fb > 1 << 16 { resync += 1; i += 4; continue; }
        if i + fb > b.len() { break; }
        let seq = u32le(&b, i + 12);
        if let Some(s) = last_seq { if seq != s.wrapping_add(1) { seqgap += 1; } }
        last_seq = Some(seq);
        let count = u16le(&b, i + 24) as usize;
        let gap = u32le(&b, i + 28) as u64;
        let co = u32le(&b, i + 52) as usize;
        let fo = u32le(&b, i + 56) as usize;
        frames += 1;
        if count > 0 {
            lost += gap;
            if gap > 0 { gaps.push((idx as f64 / SPS, gap)); }
            idx += gap;
            for k in 0..count {
                let code = u16le(&b, i + co + 2 * k) as f64;
                let fl = b[i + fo + k];
                let (ch, st) = (fl & 7, (fl >> 4) & 3);
                let m = (idx / 800) as usize;
                while ms.len() <= m { ms.push(Ms { vs: 0.0, vn: 0, is: 0.0, imin: f64::MAX, imax: f64::MIN, inn: 0, rng: 9, bad: 0 }); }
                let e = &mut ms[m];
                idx += 1;
                if st != 0 { nother += 1; e.bad += 1; continue; }
                nvalid += 1;
                chn[ch as usize] += 1;
                if ch > 3 { continue; }
                let uv = code * VREF_UV / 65536.0;
                if ch == 3 { e.vs += uv / LDO_DIV; e.vn += 1; continue; }
                let d = uv - INA_REF_UV;
                let na = match ch { 0 => { let x = d / 4.0; x + x * ppm / 1e6 + off } 1 => d * 25.0, 2 => d * 2500.0, _ => continue };
                e.is += na; e.inn += 1; e.rng = ch;
                if let Some((p0, p1)) = ph { let t = idx as f64 / SPS; if t >= p0 && t < p1 { phs[k] += na; phn[k] += 1; } }
                if na < e.imin { e.imin = na; }
                if na > e.imax { e.imax = na; }
            }
        }
        i += fb;
    }
    // per ms: OUT+, raw current, shown = raw - zero(OUT+) - az - C dV/dt (central difference over 1 ms means)
    let n = ms.len();
    let v: Vec<f64> = ms.iter().map(|e| if e.vn > 0 { e.vs / e.vn as f64 } else { f64::NAN }).collect();
    let mut shown = vec![f64::NAN; n];
    let mut out = BufWriter::new(fs::File::create(format!("{}.ms.csv", a[1])).unwrap());
    writeln!(out, "t_ms,outplus_mV,range,n,raw_mean_nA,raw_min_nA,raw_max_nA,zero_nA,cap_nA,shown_nA,bad").unwrap();
    for k in 0..n {
        let e = &ms[k];
        if e.inn == 0 { writeln!(out, "{},{:.3},{},0,,,,,,,{}", k, v[k] / 1000.0, e.rng, e.bad).unwrap(); continue; }
        let raw = e.is / e.inn as f64;
        let mv = v[k] / 1000.0;
        let z = if e.rng == 0 { zero(mv) + az } else { 0.0 };
        let dv = if k > 0 && k + 1 < n && v[k - 1].is_finite() && v[k + 1].is_finite() { (v[k + 1] - v[k - 1]) / 2.0 } else { 0.0 }; // uV per ms
        let cap = cnf * dv / 1000.0; // nF x uV/ms = fA... : nF*uV/ms = 1e-9*1e-6/1e-3 A = 1e-12 A -> /1000 nA
        shown[k] = raw - z - cap;
        writeln!(out, "{},{:.3},{},{},{:.1},{:.0},{:.0},{:.1},{:.1},{:.1},{}", k, mv, e.rng, e.inn, raw, e.imin - z, e.imax - z, z, cap, shown[k], e.bad).unwrap();
    }
    out.flush().unwrap();
    println!("{} frames, {:.3} s, {} valid samples, {} not valid, {} lost, {} seq gaps, {} resyncs", frames, idx as f64 / SPS, nvalid, nother, lost, seqgap, resync);
    println!("samples per channel {:?}", chn);
    if ph.is_some() {
        let tot: f64 = phs.iter().sum::<f64>() / phn.iter().sum::<u64>().max(1) as f64;
        let mut dev: Vec<(f64, usize, u64)> = (0..2048).filter(|&k| phn[k] > 0).map(|k| (phs[k] / phn[k] as f64 - tot, k, phn[k])).collect();
        dev.sort_by(|a, b| b.0.abs().partial_cmp(&a.0.abs()).unwrap());
        println!("phase in frame: mean {:.1} nA; largest offsets:", tot);
        for (d, k, n) in dev.iter().take(12) { println!("  pos {:4}  {:+9.1} nA  ({} samples)", k, d, n); }
        let g: Vec<String> = (0..16).map(|b| { let (s, n) = (b * 128..b * 128 + 128).fold((0.0, 0u64), |(s, n), k| (s + phs[k], n + phn[k])); format!("{:+.0}", s / n.max(1) as f64 - tot) }).collect();
        println!("  by 128-sample block: {}", g.join(" "));
    }
    for (t, g) in gaps.iter().take(30) { println!("  lost {} samples at {:.4} s", g, t); }
    if gaps.len() > 30 { println!("  ... {} gaps in all", gaps.len()); }
    // sections between events
    let evf = format!("{}.ev", a[1]);
    let evs: Vec<(f64, String)> = fs::read_to_string(&evf).unwrap_or_default().lines().filter_map(|l| {
        let p: Vec<&str> = l.splitn(4, ' ').collect();
        if p.len() == 4 { Some((p[1].parse::<f64>().ok()?, format!("{} {}", p[2], p[3]))) } else { None }
    }).collect();
    // event time in ms: from its byte position, at the stream's own byte rate
    let bpm = b.len() as f64 / n.max(1) as f64;
    let mut cuts: Vec<(usize, String)> = evs.iter().map(|(by, t)| (((by / bpm) as usize).min(n), t.clone())).collect();
    cuts.push((n, "end".into()));
    println!("section: event | ms 0-200 after: largest |shown| nA at ms | then to the next event: mean, sd of 1 ms, mean of the last 2 s");
    for w in cuts.windows(2) {
        let (s0, s1) = (w[0].0, w[1].0);
        if s1 <= s0 + 2 { continue; }
        let mut pk = (0.0f64, 0usize);
        for k in s0..(s0 + 200).min(s1) { if shown[k].is_finite() && shown[k].abs() > pk.0.abs() { pk = (shown[k], k - s0); } }
        let body: Vec<f64> = (s0 + 200..s1).filter(|&k| shown[k].is_finite()).map(|k| shown[k]).collect();
        let tail: Vec<f64> = (s1.saturating_sub(2000).max(s0)..s1).filter(|&k| shown[k].is_finite()).map(|k| shown[k]).collect();
        let mean = |x: &[f64]| if x.is_empty() { f64::NAN } else { x.iter().sum::<f64>() / x.len() as f64 };
        let mb = mean(&body);
        let sd = if body.len() > 1 { (body.iter().map(|x| (x - mb).powi(2)).sum::<f64>() / (body.len() - 1) as f64).sqrt() } else { f64::NAN };
        println!("{:7.3} s {:28} | peak {:+9.1} at {:3} ms | mean {:+8.1} sd {:6.1} last2s {:+8.1}  OUT+ {:.4} V",
                 s0 as f64 / 1000.0, w[0].1, pk.0, pk.1, mb, sd, mean(&tail), v[(s1 - 1).max(s0)] / 1e6);
    }
}
