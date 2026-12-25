//! Mean current per range of raw records as the page's engine gives it, and the zero the headers carry: ranges <raw.bin>...
use pa_dsp::Pairer;
use pa_proto::Decoder;

fn main() {
    for a in std::env::args().skip(1) {
        let d = std::fs::read(&a).unwrap();
        let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
        let (mut g, mut ends, mut corr, mut frames, mut fl) = ([i64::MIN; 9], None, 0, 0, 0);
        for c in d.chunks(1 << 20) {
            de.feed(c);
            while let Some(f) = de.next_frame() {
                if f.hdr.count > 0 {
                    frames += 1;
                    fl |= f.hdr.flags;
                    corr = f.hdr.corr_na;
                    if f.hdr.ends.is_some() { ends = f.hdr.ends; }
                    let k = if f.hdr.seq & 1 == 1 { 8 } else { ((f.hdr.seq >> 1) & 7) as usize };
                    g[k] = f.hdr.g24 as i64;
                }
                p.push_frame(&f, &mut o);
            }
        }
        p.flush(&mut o);
        println!("{}: {frames} frames, flags {fl:#x}", a.rsplit('/').next().unwrap());
        for r in 0..3u8 {
            let v: Vec<(f64, f64)> = o.iter().filter(|q| q.ok && q.range == r).map(|q| (q.amps, q.volts)).collect();
            if v.is_empty() { continue; }
            let n = v.len() as f64;
            let m = v.iter().map(|x| x.0).sum::<f64>() / n;
            // Spread of the means of 10 ms: how sure the mean is.
            let b: Vec<f64> = v.chunks_exact(4000).map(|c| c.iter().map(|x| x.0).sum::<f64>() / 4000.0).collect();
            let sd = (b.iter().map(|x| (x - m).powi(2)).sum::<f64>() / b.len().max(1) as f64).sqrt();
            println!("   {}: {:.4} mA, 10 ms means {:.4} mA rms, {} points, {:.4} V", ["LOW", "MID", "HIGH"][r as usize], m * 1e3, sd * 1e3, v.len(), v.iter().map(|x| x.1).sum::<f64>() / n);
        }
        println!("   corr_na {corr}; ends {ends:?}; g24: gains {:?}, MID over LOW {} nA, HIGH over LOW {} uA, knee {} at {} uA, C {} nF, volts {} uV", &g[0..3], g[3], g[4], g[5], g[6], g[7], g[8]);
    }
}
