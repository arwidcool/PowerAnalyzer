//! What is left of the range change into HIGH: rspk <raw.bin>...: points from the first one after it, mA
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn main() {
    let (mut worst, mut sq, mut m) = (0f64, 0f64, 0u32);
    let show = std::env::var("SHOW").is_ok();
    for n in std::env::args().skip(1) {
        let d = std::fs::read(&n).unwrap();
        let (mut de, mut p, mut o): (Decoder, Pairer, Vec<Point>) = (Decoder::new(), Pairer::default(), vec![]);
        for c in d.chunks(1 << 20) {
            de.feed(c);
            while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); }
        }
        p.flush(&mut o);
        for k in 1..o.len().saturating_sub(80) {
            if o[k].range == 2 && o[k - 1].range == 1 {
                let v: Vec<f64> = o[k..k + 80].iter().filter(|p| p.ok).map(|p| p.amps * 1e3).collect();
                if v.len() < 60 { continue; }
                let l: f64 = o[k.saturating_sub(12)..k].iter().rev().filter(|p| p.ok).take(4).map(|p| p.amps * 1e3).sum::<f64>() / 4.0;
                let e = v[24..34].iter().sum::<f64>() / 10.0;
                let r: Vec<f64> = (0..24).map(|j| v[j] - (l + (e - l) * j as f64 / 29.0)).collect();
                let w = r.iter().fold(0f64, |a, x| a.max(x.abs()));
                worst = worst.max(w); sq += r.iter().map(|x| x * x).sum::<f64>(); m += 24;
                if show { println!("{} before {l:.0}: {}", n.rsplit('/').next().unwrap(), v[..26].iter().map(|x| format!("{x:.0}")).collect::<Vec<_>>().join(" ")); }
            }
        }
    }
    println!("changes {}, worst {worst:.0} mA, rms {:.1} mA", m / 24, (sq / m as f64).sqrt());
}
