//! Mean code of the current samples by their place after the voltage sample, and how many samples a point holds: slotbias <raw.bin>...
use pa_proto::{Channel, Decoder, SampleState};

fn main() {
    for a in std::env::args().skip(1) {
        let d = std::fs::read(&a).unwrap();
        let mut de = Decoder::new();
        de.feed(&d);
        let (mut s, mut n, mut after, mut sq) = ([0f64; 12], [0f64; 12], 99usize, [0f64; 12]);
        let (mut order, mut per) = (String::new(), std::collections::BTreeMap::<(u64, usize), (f64, f64)>::new());
        let (mut slot, mut bin, mut codes, mut places) = (0u64, 0u64, 0f64, vec![]);
        while let Some(f) = de.next_frame() {
            for k in 0..f.hdr.count as usize {
                let (ch, st, code) = (Channel::from_flag(f.flags[k]), SampleState::from_flag(f.flags[k]), f.code(k) as f64);
                if order.len() < 40 { order.push(match ch { Channel::Volt => 'V', Channel::High | Channel::Mid | Channel::Low => 'C', _ => 'x' }); }
                // Points of 2.5 us, slots of 1 us: a slot belongs to the point it starts in.
                let b = slot * 4 / 10;
                if b != bin {
                    if !places.is_empty() { let e = per.entry((0, places.len())).or_default(); e.0 += codes / places.len() as f64; e.1 += 1.0; }
                    bin = b; codes = 0.0; places.clear();
                }
                slot += 1;
                if ch == Channel::Volt { after = 0; continue; }
                after += 1;
                if st != SampleState::Valid { continue; }
                let i = after.min(11);
                s[i] += code; sq[i] += code * code; n[i] += 1.0;
                codes += code; places.push(i);
            }
        }
        println!("{} order {order}", a.rsplit('/').next().unwrap());
        for i in 0..12 { if n[i] > 0.0 { let m = s[i] / n[i]; println!("   {i} after the voltage: mean code {m:.3} +- {:.3}, {} samples", ((sq[i] / n[i] - m * m) / n[i]).sqrt(), n[i]); } }
        for ((_, k), e) in &per { println!("   points of {k} samples: mean code {:.3}, {} of them", e.0 / e.1, e.1); }
    }
}
