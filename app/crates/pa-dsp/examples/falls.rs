//! Falls of the voltage with nothing connected: what the capacitor on OUT+ pushes, what the page shows, and how much of that is noise.
//!   falls <raw.bin>
use pa_dsp::Pairer;
use pa_proto::Decoder;

fn stat(x: &[f64]) -> (f64, f64, f64, f64) {
    let n = x.len().max(1) as f64;
    let m = x.iter().sum::<f64>() / n;
    let r = (x.iter().map(|v| (v - m).powi(2)).sum::<f64>() / n).sqrt();
    (m * 1e3, r * 1e3, x.iter().fold(f64::MAX, |a, b| a.min(*b)) * 1e3, x.iter().fold(f64::MIN, |a, b| a.max(*b)) * 1e3)
}

fn main() {
    let data = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let (mut d, mut p, mut o) = (Decoder::new(), Pairer::default(), Vec::new());
    d.feed(&data);
    while let Some(f) = d.next_frame() {
        p.push_frame(&f, &mut o);
    }
    p.flush(&mut o);
    let mut i = 0;
    while i < o.len() {
        if o[i].range != 2 {
            i += 1;
            continue;
        }
        let e = i + o[i..].iter().take_while(|q| q.range == 2).count();
        if e - i > 4000 {
            let a: Vec<f64> = o[i + 800..e - 400].iter().filter(|q| q.ok).map(|q| q.amps).collect();
            let (m, r, lo, hi) = stat(&a);
            let v = (o[i].volts, o[e - 1].volts);
            let cap = 44e-6 * (v.1 - v.0) / ((e - i) as f64 / 4e5) * 1e3;
            let blk = |k: usize| stat(&a.chunks_exact(k).map(|c| c.iter().sum::<f64>() / k as f64).collect::<Vec<_>>()).1;
            let turn = a.windows(2).filter(|w| (w[0] - m / 1e3) * (w[1] - m / 1e3) < 0.0).count() as f64 / a.len() as f64;
            let first = stat(&o[i..i + 800].iter().map(|q| q.amps).collect::<Vec<_>>());
            println!("{:.3} s {:.2} to {:.2} V in {:.1} ms: capacitor {cap:.2} mA; shown mean {m:.3}, rms {r:.2}, {lo:.1} to {hi:.1} mA; mean of 40: rms {:.3}, of 400: {:.3}; changes sign {:.0} %; first 2 ms {:.1} to {:.1}",
                o[i].t as f64 / 4e5, v.0, v.1, (e - i) as f64 / 400.0, blk(40), blk(400), turn * 100.0, first.2, first.3);
        }
        i = e;
    }
}
