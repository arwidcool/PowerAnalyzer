//! Highest and lowest single reading of OUT+ while the output relay is closed, by the relay bits of the frames, and the highest with it open. posts <record>..: per closed stretch: from s, to s, highest V at s, single readings over 4.30 and 4.35 V.
use pa_dsp::{pair::pause_before, Pairer};
use pa_proto::{Channel, Decoder, SampleState, RLY_CHANGE, RLY_KNOWN, RLY_OUT};
fn main() {
    for f in std::env::args().skip(1) {
        let d = std::fs::read(&f).unwrap();
        let (mut de, mut p, mut o, mut t0) = (Decoder::new(), Pairer::default(), vec![], None);
        // closed since, last, highest, at, over 4.30, over 4.35
        let (mut s, mut open, mut unknown): (Option<(f64, f64, f64, f64, u32, u32)>, (f64, f64), u64) = (None, (0.0, 0.0), 0);
        let say = |x: (f64, f64, f64, f64, u32, u32)| println!("closed {:.4} to {:.4} s: highest {:.4} V at {:.6} s, over 4.30 V {}, over 4.35 V {}", x.0, x.1, x.2, x.3, x.4, x.5);
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
            let mut at = p.data_time(&f.hdr);
            let z = *t0.get_or_insert(at);
            p.push_frame(&f, &mut o); o.clear();
            if f.hdr.relays & RLY_KNOWN == 0 { unknown += 1; }
            // a frame in which a relay moves counts as closed as a whole
            let closed = f.hdr.relays & RLY_OUT != 0 || f.hdr.relays & RLY_CHANGE != 0;
            for j in 0..f.hdr.count as usize {
                at += pause_before(&f.hdr, f.flags, j);
                if Channel::from_flag(f.flags[j]) == Channel::Volt && SampleState::from_flag(f.flags[j]) == SampleState::Valid {
                    let (v, t) = (p.conv.volts(f.code(j)), (at - z) as f64 / 4e6);
                    if closed {
                        let x = s.get_or_insert((t, t, 0.0, t, 0, 0));
                        x.1 = t; if v > x.2 { x.2 = v; x.3 = t; } x.4 += (v > 4.30) as u32; x.5 += (v > 4.35) as u32;
                    } else { if v > open.0 { open = (v, t); } if let Some(x) = s.take() { say(x); } }
                }
                at += 4;
            }
        } }
        if let Some(x) = s { say(x); }
        println!("open: highest {:.4} V at {:.4} s; frames without relay bits {unknown}", open.0, open.1);
    }
}
