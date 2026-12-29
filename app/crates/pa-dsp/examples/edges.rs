//! Every return of MID from its lower end behind a change from LOW, raw: edges <record>..: E, record, s, OUT+, LOW uA (the middle one), us from the change to the return, last LOW, then each
//! sample from 6 us before to 45 us behind: us:uA:place in the 50 frames, `v` with OUT+ in 0.1 mV instead of uA. The return: 3 readings in a row off the end behind 16 at it.
use pa_dsp::{pair::pause_before, Pairer};
use pa_proto::{Channel, Decoder, SampleState};
fn main() {
    for n in std::env::args().skip(1) {
        let d = std::fs::read(&n).unwrap();
        let (mut de, mut p, mut o, mut volt, mut first) = (Decoder::new(), Pairer::default(), vec![], 0.0, None);
        let (mut h, mut was, mut far, mut off, mut t0, mut low) = ([0.0f64; 8], Channel::High, 0, 0, 0u64, [0.0; 2]);
        let mut near: std::collections::VecDeque<(u64, bool, f64, u32)> = Default::default();
        let (mut back, mut at0): (Option<(u64, f64)>, u64) = (None, 0);
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
            let mut at = p.data_time(&f.hdr);
            first.get_or_insert(at);
            p.push_frame(&f, &mut o); o.clear();
            for j in 0..f.hdr.count as usize {
                at += pause_before(&f.hdr, f.flags, j);
                let (ch, ok) = (Channel::from_flag(f.flags[j]), SampleState::from_flag(f.flags[j]) == SampleState::Valid);
                let place = f.hdr.first.wrapping_add(j as u32);
                if ch == Channel::Volt { if ok { volt = p.conv.volts(f.code(j)); near.push_back((at, true, volt * 1e4, place)); } }
                else if ok || ch == was {
                    if ch == Channel::Low && ok { if was != ch { h = [0.0; 8]; } h.rotate_left(1); h[7] = p.conv.amps(ch, f.code(j), volt).unwrap_or(0.0) * 1e6; }
                    if ch == Channel::Mid {
                        if was == Channel::Low { let mut s = h; s.sort_by(f64::total_cmp); low = [s[4], h[7]]; t0 = at; (far, off) = (0, 0); }
                        near.push_back((at, false, p.conv.amps(ch, f.code(j), volt).unwrap_or(0.0) * 1e6, place));
                        if f.code(j) < 107 { far = if off >= 3 { 1 } else { far + 1 }; off = 0; } else {
                            if off == 0 { at0 = at; }
                            off += 1;
                            if off == 3 && far >= 16 && t0 > 0 && (60..2700).contains(&(at0 - t0)) && back.is_none() { back = Some((at0, volt)); }
                        }
                    }
                    was = ch;
                }
                while near.front().is_some_and(|x| x.0 + 260 < at) { near.pop_front(); }
                if let Some((a, v)) = back.filter(|b| at > b.0 + 180) {
                    let l: String = near.iter().filter(|x| x.0 + 24 >= a && x.0 <= a + 180).map(|x| format!(" {}{:.2}:{:.0}:{}", if x.1 { "v" } else { "" }, (x.0 as f64 - a as f64) / 4.0, x.2, x.3)).collect();
                    println!("E {} {:.4} {v:.3} {:.1} {:.0} {:.1}{l}", n.rsplit('/').next().unwrap().split('-').next().unwrap(), (t0 - first.unwrap()) as f64 / 4e6, low[0], (a - t0) as f64 / 4.0, low[1]);
                    back = None;
                }
                at += 4;
            }
        } }
    }
}
