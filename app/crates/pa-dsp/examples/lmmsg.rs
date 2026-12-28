//! OUT+ while messages go on, by the range that is set and stays: spread of 20 us and 0.2 ms means. lmmsg <file>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() { let d = std::fs::read(std::env::args().nth(1).unwrap()).unwrap(); let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], vec![]); p.plain = true;
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } } p.flush(&mut o); v.append(&mut o);
    let mut k = 0; while k < v.len() { let r = v[k].range; let mut e = k; while e < v.len() && v[e].range == r { e += 1; } if e - k > 800_000 { let w = &v[k + 40_000..e - 40_000];
        println!("{} for {:.1} s", ["LOW", "MID", "HIGH"][r as usize], w.len() as f64 / 4e5);
        for n in [8usize, 80] { let mut m: Vec<f64> = w.chunks_exact(n).map(|c| c.iter().map(|p| p.volts).sum::<f64>() / n as f64 * 1e3).collect(); m.sort_by(f64::total_cmp); let q = |f: f64| m[((m.len() - 1) as f64 * f) as usize]; let h = q(0.5); println!("   OUT+ in {:4.0} us means, mV from the middle: 0.1 % {:.2}, 1 % {:.2}, 99 % {:+.2}, 99.9 % {:+.2}", n as f64 * 2.5, q(0.001) - h, q(0.01) - h, q(0.99) - h, q(0.999) - h); }
        let mut i: Vec<f64> = w.chunks_exact(80).map(|c| c.iter().map(|p| p.amps).sum::<f64>() / 80.0 * 1e6).collect(); i.sort_by(f64::total_cmp); println!("   current in 0.2 ms means {:.0} to {:.0} uA", i[0], i[i.len() - 1]); } k = e; } }
