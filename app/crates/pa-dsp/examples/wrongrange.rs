//! Changes to MID the unit sampled late: LOW read as valid behind its own break-down (three readings in a row fall from over 150 uA to under 20) while MID comes only later.
//! wrongrange <record>..: s, OUT+, how long LOW went on, us. And how many changes LOW to MID there were in all, with the longest normal gap.
use pa_dsp::{pair::pause_before, Pairer};
use pa_proto::{Channel, Decoder, SampleState};
fn main() {
    for f in std::env::args().skip(1) {
        let d = std::fs::read(&f).unwrap();
        let (mut de, mut p, mut o, mut volt, mut t0) = (Decoder::new(), Pairer::default(), vec![], 0.0, None);
        let (mut h, mut fell, mut n, mut bad, mut was) = ([0.0f64; 4], None::<u64>, 0, 0, Channel::Low);
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
            let mut at = p.data_time(&f.hdr);
            t0.get_or_insert(at);
            p.push_frame(&f, &mut o); o.clear();
            for j in 0..f.hdr.count as usize {
                at += pause_before(&f.hdr, f.flags, j);
                let (ch, st) = (Channel::from_flag(f.flags[j]), SampleState::from_flag(f.flags[j]));
                match ch {
                    Channel::Volt => if st == SampleState::Valid { volt = p.conv.volts(f.code(j)); },
                    Channel::Low => {
                        was = Channel::Low;
                        if st == SampleState::Valid {
                            let a = p.conv.amps(ch, f.code(j), volt).unwrap_or(0.0) * 1e6;
                            h.rotate_left(1); h[3] = a;
                            if fell.is_none() && h[0] > 150.0 && h[3] < 20.0 { fell = Some(at); }
                            if fell.is_some_and(|x| at > x + 8000) { fell = None; }
                        } else { h = [0.0; 4]; }
                    }
                    Channel::Mid | Channel::High => {
                        if was == Channel::Low { n += 1; if let Some(x) = fell.take() { bad += 1; println!("{:.4} s {volt:.3} V LOW read on for {:.0} us", (x - t0.unwrap()) as f64 / 4e6, (at - x) as f64 / 4.0); } }
                        was = ch; h = [0.0; 4]; fell = None;
                    }
                    _ => {}
                }
                at += 4;
            }
        } }
        println!("{} changes {n}, late {bad}", f.rsplit('/').next().unwrap());
    }
}
