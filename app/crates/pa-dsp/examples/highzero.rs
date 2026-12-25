//! Where a mean current comes from: the mean code by hand against the engine's stages. highzero <raw.bin>
use pa_dsp::{Converter, Pairer};
use pa_proto::{Channel, Decoder, SampleState};

fn main() {
    for a in std::env::args().skip(1) {
        let d = std::fs::read(&a).unwrap();
        let (mut de, mut p, mut o, mut conv) = (Decoder::new(), Pairer::default(), vec![], Converter::default());
        let (mut n, mut s, mut each, mut hist) = ([0f64; 4], [0f64; 4], [0f64; 4], std::collections::BTreeMap::<u16, u32>::new());
        de.feed(&d);
        while let Some(f) = de.next_frame() {
            conv.absorb(&f.hdr);
            for k in 0..f.hdr.count as usize {
                let (ch, st, code) = (Channel::from_flag(f.flags[k]), SampleState::from_flag(f.flags[k]), f.code(k));
                let c = match ch { Channel::Low => 0, Channel::Mid => 1, Channel::High => 2, _ => 3 };
                if st != SampleState::Valid { continue; }
                n[c] += 1.0;
                s[c] += code as f64;
                if c < 3 { each[c] += conv.amps(ch, code, 5.0003).unwrap(); if c == 2 { *hist.entry(code).or_default() += 1; } }
            }
            p.push_frame(&f, &mut o);
        }
        p.flush(&mut o);
        println!("{} cal {:?}", a.rsplit('/').next().unwrap(), conv.cal);
        for (c, ch) in [Channel::Low, Channel::Mid, Channel::High].into_iter().enumerate() {
            if n[c] == 0.0 { continue; }
            let m = s[c] / n[c];
            let (lo, hi) = (conv.amps(ch, m.floor() as u16, 5.0003).unwrap(), conv.amps(ch, m.ceil() as u16, 5.0003).unwrap());
            let v: Vec<f64> = o.iter().filter(|q| q.ok && q.range as usize == c).map(|q| q.amps).collect();
            println!("  ch {c}: mean code {m:.3} of {}; amps at the mean code {:.4} mA; mean of amps per sample {:.4} mA; engine {:.4} mA of {}", n[c], (lo + (hi - lo) * m.fract()) * 1e3, each[c] / n[c] * 1e3, v.iter().sum::<f64>() / v.len() as f64 * 1e3, v.len());
        }
        // The points as converted, against the engine's, over time.
        let mut raw = std::collections::BTreeMap::<u64, (f64, f64, f64, f64)>::new();
        for q in o.iter().filter(|q| q.ok) { let e = raw.entry(q.t / 20_000).or_default(); e.0 += q.amps; e.1 += 1.0; if q.amps.abs() > 0.02 { e.2 += q.amps; e.3 += 1.0; } }
        let l: Vec<String> = raw.iter().map(|(k, e)| format!("{}:{:.3}{}", k * 50, e.0 / e.1 * 1e3, if e.3 > 0.0 { format!("({} far, {:.2} mA together)", e.3, e.2 / e.1 * 1e3) } else { String::new() })).collect();
        println!("  engine, mA per 50 ms (ms:mean) {}", l.join(" "));
        let t: u32 = hist.values().sum();
        if t > 0 { let k: Vec<_> = hist.iter().collect(); println!("  HIGH codes from {} to {}", k[0].0, k[k.len() - 1].0); }
    }
}
