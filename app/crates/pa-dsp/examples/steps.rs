//! Scores every voltage step of a raw record the way the app draws it: same decoder, same pairing, same subtraction.
//!   steps <raw.bin> <raw.bin.ev> [step number to print]
//! .ev lines: seconds, byte offset, "SENT", command. With nothing connected every value is error.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
use std::io::{Read, Seek, SeekFrom};

const BEFORE: usize = 800_000;
const AFTER: usize = 1_600_000;

fn worst(p: &[Point], n: usize) -> f64 {
    p.chunks(n)
        .filter_map(|c| {
            let (mut s, mut k) = (0.0, 0);
            for q in c.iter().filter(|q| q.ok) {
                s += q.amps;
                k += 1;
            }
            (k * 2 > n.min(c.len())).then(|| (s / k as f64).abs())
        })
        .fold(0.0, f64::max)
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let mut f = std::fs::File::open(&a[1]).unwrap();
    let size = f.metadata().unwrap().len() as usize;
    let ev = std::fs::read_to_string(&a[2]).unwrap();
    let show: usize = a.get(3).map_or(usize::MAX, |s| s.parse().unwrap());
    let mut v: Vec<(usize, f64)> = Vec::new();
    for l in ev.lines() {
        let w: Vec<&str> = l.split_whitespace().collect();
        if let Some(k) = w.iter().position(|x| *x == "vout") {
            v.push((w[1].parse().unwrap(), w[k + 1].parse().unwrap()));
        }
    }
    println!("  from     to | worst error, uA: one sample   20 us  0.1 ms    1 ms | gaps  no value, ms | rest, 0.1 ms, uA");
    let mut all: Vec<[f64; 4]> = Vec::new();
    let (mut gaps, mut lost_ms) = (0, 0.0);
    let mut kicks: Vec<(f64, f64)> = Vec::new();
    for k in 1..v.len() {
        let at = v[k].0.saturating_sub(BEFORE);
        let to = (v[k].0 + AFTER).min(size).min(v.get(k + 1).map_or(size, |x| x.0));
        let mut b = vec![0u8; to - at];
        f.seek(SeekFrom::Start(at as u64)).unwrap();
        f.read_exact(&mut b).unwrap();
        // CAP="nF at 7 V,nF per V": another capacitor value in place of the one the unit sent
        if let Ok(c) = std::env::var("CAP") {
            let c: Vec<f64> = c.split(',').map(|x| x.parse().unwrap()).collect();
            let rd = |b: &[u8], o: usize| i32::from_le_bytes(b[o..o + 4].try_into().unwrap());
            let mut o = 0;
            while o + 88 < b.len() {
                if &b[o..o + 4] != b"PAS1" {
                    o += 1;
                    continue;
                }
                let s = rd(&b, o + 12) as u32;
                if s % 2 == 0 && (s >> 1) & 7 == 7 {
                    let nf = (c[0] + c[1] * (rd(&b, o + 64) as f64 * 1e-6 - 7.0)) as i32;
                    b[o + 49..o + 52].copy_from_slice(&nf.to_le_bytes()[..3]);
                }
                o += rd(&b, o + 8).max(64) as usize;
            }
        }
        let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
        d.feed(&b);
        while let Some(fr) = d.next_frame() {
            p.push_frame(&fr, &mut out);
        }
        p.flush(&mut out);
        // the command's place: its share of the bytes
        let c = (v[k].0 - at) as f64 / (to - at) as f64 * out.len() as f64;
        let c = c as usize;
        let rest = &out[c.saturating_sub(60_000).max(20_000).min(c)..c.saturating_sub(8_000).max(20_000)];
        let mv = &out[c.saturating_sub(8_000)..];
        let e = [worst(mv, 1), worst(mv, 8), worst(mv, 40), worst(mv, 400)].map(|x| x * 1e6);
        // the 0.1 ms after LOW changes to MID: mean of the samples there, and the worst one
        if let Some(i) = mv.windows(7).position(|w| w[0].range == 0 && w[1..].iter().all(|q| q.range == 1)) {
            if std::env::var("KICK").is_ok() {
                let l: Vec<String> = mv[i - 4..(i + 81).min(mv.len())].iter().map(|q| if q.ok { format!("{:.0}", q.amps * 1e6) } else { "-".into() }).collect();
                println!("KICK {}", l.join(" "));
            }
            let o: Vec<f64> = mv[i + 1..(i + 41).min(mv.len())].iter().filter(|q| q.ok).map(|q| q.amps * 1e6).collect();
            if !o.is_empty() {
                kicks.push((o.iter().sum::<f64>().abs() / o.len() as f64, o.iter().fold(0.0, |a: f64, x| a.max(x.abs()))));
            }
        }
        let g = mv.iter().filter(|q| !q.ok && !q.skip).count();
        let (mut s, mut n) = (0.0, 0);
        for q in rest.chunks(40) {
            let m = q.iter().filter(|q| q.ok).map(|q| q.amps).sum::<f64>() / q.iter().filter(|q| q.ok).count().max(1) as f64;
            s += m * m;
            n += 1;
        }
        println!("{:6.2} {:6.2} | {:27.0} {:7.0} {:7.0} {:7.1} | {:5} {:8.2} | {:.2}", v[k - 1].1, v[k].1, e[0], e[1], e[2], e[3], g,
            g as f64 / 400.0, (s / n.max(1) as f64).sqrt() * 1e6);
        if k == show {
            for (i, q) in mv.chunks(400).enumerate().take(200) {
                let o: Vec<&Point> = q.iter().filter(|q| q.ok).collect();
                let n = o.len().max(1) as f64;
                println!("   {:4} ms {:9.4} V {:10.1} uA range {} n {}", i, o.iter().map(|q| q.volts).sum::<f64>() / n,
                    o.iter().map(|q| q.amps).sum::<f64>() / n * 1e6, o.last().map_or(9, |q| q.range), o.len());
            }
        }
        gaps += g;
        lost_ms += g as f64 / 400.0;
        all.push(e);
    }
    let m = |j: usize, w: bool| {
        let mut x: Vec<f64> = all.iter().map(|e| e[j]).collect();
        x.sort_by(f64::total_cmp);
        if w { *x.last().unwrap() } else { x[x.len() / 2] }
    };
    println!("{} steps. median: sample {:.0}, 20 us {:.0}, 0.1 ms {:.0}, 1 ms {:.1} uA. worst: {:.0}, {:.0}, {:.0}, {:.1} uA. gap points {} ({:.2} ms)",
        all.len(), m(0, false), m(1, false), m(2, false), m(3, false), m(0, true), m(1, true), m(2, true), m(3, true), gaps, lost_ms);
    let k = |f: fn(&(f64, f64)) -> f64| {
        let mut x: Vec<f64> = kicks.iter().map(f).collect();
        x.sort_by(f64::total_cmp);
        (x.get(x.len() / 2).copied().unwrap_or(0.0), x.last().copied().unwrap_or(0.0))
    };
    let (a, b) = (k(|x| x.0), k(|x| x.1));
    println!("{} changes LOW to MID, first 0.1 ms: mean median {:.0}, worst {:.0} uA; one sample median {:.0}, worst {:.0} uA", kicks.len(), a.0, a.1, b.0, b.1);
}
