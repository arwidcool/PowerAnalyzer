//! A part of a raw stream as its own file, whole pieces of 64 kB: lmcut <record> <out> <from s> <to s>. Without <out>: where OUT+ jumps by over 50 mV.
use pa_dsp::Pairer;
use pa_proto::{Channel, Decoder, SampleState};
use std::io::Write;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let mut w = a.get(2).map(|n| (std::fs::File::create_new(n).unwrap(), a[3].parse::<f64>().unwrap(), a[4].parse::<f64>().unwrap()));
    let (mut de, mut p, mut o, mut t0, mut last, mut said) = (Decoder::new(), Pairer::default(), vec![], None, 0.0f64, -9.0f64);
    for c in d.chunks(1 << 16) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let at = p.data_time(&f.hdr);
            p.push_frame(&f, &mut o);
            o.clear();
            last = (at - *t0.get_or_insert(at)) as f64 / 4e6;
            if w.is_none() {
                let v = (0..f.hdr.count as usize).filter(|&k| Channel::from_flag(f.flags[k]) == Channel::Volt && SampleState::from_flag(f.flags[k]) == SampleState::Valid).map(|k| p.conv.volts(f.code(k)) as f64).fold((9.0f64, -9.0f64), |q, x| (q.0.min(x), q.1.max(x)));
                if v.1 - v.0 > 0.05 && last - said > 0.05 { said = last; println!("{last:9.4} s OUT+ {:.4} to {:.4} V", v.0, v.1); }
            }
        }
        if let Some((f, from, to)) = &mut w { if last >= *from && last <= *to { f.write_all(c).unwrap(); } }
    }
    println!("{last:.2} s in all");
}
