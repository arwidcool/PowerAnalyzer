//! How much short means of the current move in a raw record: `... --example windows -- <file> <from s> <to s> [...]`.
use pa_dsp::Pairer;
use pa_proto::Decoder;
use std::io::Read;

fn sd(x: &[f64]) -> (f64, f64) {
    let m = x.iter().sum::<f64>() / x.len() as f64;
    (m, (x.iter().map(|v| (v - m) * (v - m)).sum::<f64>() / (x.len() - 1) as f64).sqrt())
}

fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    let r: Vec<(f64, f64)> = a[1..].chunks(2).map(|c| (c[0].parse().unwrap(), c[1].parse().unwrap())).collect();
    let mut f = std::fs::File::open(&a[0]).unwrap();
    let (mut d, mut p, mut out, mut buf) = (Decoder::new(), Pairer::default(), Vec::new(), vec![0u8; 1 << 18]);
    // 1 ms means of every range, nA and V
    let mut ms: Vec<(Vec<f64>, Vec<f64>)> = vec![Default::default(); r.len()];
    let (mut t0, mut at, mut si, mut sv, mut n) = (None, 0i64, 0.0, 0.0, 0u32);
    loop {
        let k = f.read(&mut buf).unwrap();
        if k == 0 { break; }
        d.feed(&buf[..k]);
        while let Some(fr) = d.next_frame() {
            out.clear();
            p.push_frame(&fr, &mut out);
            for q in &out {
                let t = q.t as i64;
                let m = (t - *t0.get_or_insert(t)) / 400;
                if m != at {
                    if n > 200 {
                        for (i, (lo, hi)) in r.iter().enumerate() {
                            let s = at as f64 / 1000.0;
                            if s >= *lo && s < *hi { ms[i].0.push(si / n as f64 * 1e9); ms[i].1.push(sv / n as f64); }
                        }
                    }
                    (at, si, sv, n) = (m, 0.0, 0.0, 0);
                }
                if q.ok { si += q.amps; sv += q.volts; n += 1; }
            }
        }
    }
    for ((lo, hi), (i, v)) in r.iter().zip(&ms) {
        print!("{lo:5} to {hi:5} s  {:9.5} V  sd nA of means over", sd(v).0);
        for w in [1usize, 2, 5, 10, 20, 50, 100, 200, 500, 1000] {
            let x: Vec<f64> = i.chunks_exact(w).map(|c| c.iter().sum::<f64>() / w as f64).collect();
            print!("  {w} ms {:.0}", sd(&x).1);
        }
        // the strongest line of the 1 ms means, 2 to 400 Hz
        let (m, _) = sd(i);
        let n = i.len().min(8000);
        let mut best = (0.0, 0.0);
        for k in 4..(n * 4 / 10) {
            let f = k as f64 / n as f64;
            let (mut c, mut s) = (0.0, 0.0);
            for (j, x) in i[..n].iter().enumerate() {
                let ph = std::f64::consts::TAU * f * j as f64;
                c += (x - m) * ph.cos();
                s += (x - m) * ph.sin();
            }
            let amp = 2.0 * (c * c + s * s).sqrt() / n as f64;
            if amp > best.1 { best = (f * 1000.0, amp); }
        }
        println!("  | strongest line {:.2} Hz, {:.0} nA peak", best.0, best.1);
    }
}
