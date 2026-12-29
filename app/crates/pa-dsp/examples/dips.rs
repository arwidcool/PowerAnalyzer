//! Lowest and highest single reading, raw, of OUT+ and of the current, by slices: dips <record> <slice ms> [from s] [to s] [mV: only slices whose OUT+ spreads more]. s, OUT+ low (ms in), high, current low, high (ms in), ranges seen.
use pa_dsp::{pair::pause_before, Pairer};
use pa_proto::{Channel, Decoder, SampleState};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let g = |i: usize, d: f64| a.get(i).map_or(d, |x| x.parse::<f64>().unwrap());
    let (sl, from, to, mv) = (g(2, 100.0) * 1e-3, g(3, 0.0), g(4, 1e9), g(5, 0.0));
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o, mut volt, mut t0) = (Decoder::new(), Pairer::default(), vec![], 0.0, None);
    let new = || ((9e9, 0.0), (-9e9, 0.0), (9e9, 0.0), (-9e9, 0.0), [0u32; 3]);
    let (mut n, mut s) = (0u64, new());
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
        let mut at = p.data_time(&f.hdr);
        let z = *t0.get_or_insert(at);
        p.push_frame(&f, &mut o); o.clear();
        for j in 0..f.hdr.count as usize {
            at += pause_before(&f.hdr, f.flags, j);
            let t = (at - z) as f64 / 4e6;
            let k = (t / sl) as u64;
            if k != n {
                let b = n as f64 * sl;
                if s.0 .0 < 8e9 && b >= from && b <= to && (s.1 .0 - s.0 .0) * 1e3 >= mv { println!("{b:.4} OUT+ {:.4} ({:.3}) {:.4} ({:.3}) | {:.2} ({:.3}) {:.2} mA ({:.3}) | L{} M{} H{}", s.0 .0, (s.0 .1 - b) * 1e3, s.1 .0, (s.1 .1 - b) * 1e3, s.2 .0 * 1e3, (s.2 .1 - b) * 1e3, s.3 .0 * 1e3, (s.3 .1 - b) * 1e3, s.4[0], s.4[1], s.4[2]); }
                n = k; s = new();
            }
            let ch = Channel::from_flag(f.flags[j]);
            if SampleState::from_flag(f.flags[j]) == SampleState::Valid {
                if ch == Channel::Volt { volt = p.conv.volts(f.code(j)); if volt < s.0 .0 { s.0 = (volt, t); } if volt > s.1 .0 { s.1 = (volt, t); } }
                else if let Some(i) = p.conv.amps(ch, f.code(j), volt) { if i < s.2 .0 { s.2 = (i, t); } if i > s.3 .0 { s.3 = (i, t); } match ch { Channel::Low => s.4[0] += 1, Channel::Mid => s.4[1] += 1, Channel::High => s.4[2] += 1, _ => {} } }
            }
            at += 4;
        }
    } }
}
