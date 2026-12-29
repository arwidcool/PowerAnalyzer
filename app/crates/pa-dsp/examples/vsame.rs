//! One number over every bit of every point that is in no step of the set voltage, normal view and load alone: the same in two builds means nothing changed there.
//! A step: from 2,500 points ahead of the mark to 40 ms behind it, or 5 ms behind the last frame the unit marks as a move. vsame <record>..
use pa_dsp::Pairer;
use pa_proto::{Decoder, F_MOVE, MOVE_OFF};
fn main() {
    for f in std::env::args().skip(1) {
        let d = std::fs::read(&f).unwrap();
        let (mut de, mut p, mut st, mut run) = (Decoder::new(), Pairer::default(), Vec::<(u32, u64, u64)>::new(), 0);
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
            let from = p.data_time(&f.hdr) / 10;
            p.skip_frame(&f);
            let end = p.position().1 / 10;
            run = f.hdr.run;
            if f.hdr.move_at != 0 && f.hdr.move_at & MOVE_OFF == 0 { st.push((run, from.saturating_sub(2_500), end + 16_000)); }
            if f.hdr.flags & F_MOVE != 0 { if let Some(s) = st.last_mut().filter(|s| s.0 == run && s.2 >= from) { s.2 = s.2.max(end + 2_000); } }
        } }
        for alone in [false, true] {
            let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
            p.alone(alone.then_some(0.0));
            let (mut h, mut n, mut left, mut k) = (0xcbf29ce484222325u64, 0u64, 0u64, 0);
            let mut eat = |o: &mut Vec<pa_dsp::Point>, run: u32| for q in o.drain(..) {
                while st.get(k).is_some_and(|s| s.0 == run && s.2 < q.t) { k += 1; }
                if st[k.min(st.len())..].iter().take(3).any(|s| (s.1..=s.2).contains(&q.t)) { left += 1; continue; }
                n += 1;
                for x in [q.t, q.amps.to_bits(), q.volts.to_bits(), q.watts.to_bits(), q.range as u64 | (q.ok as u64) << 8 | (q.skip as u64) << 9 | (q.v_only as u64) << 10 | (q.own as u64) << 11 | (q.cause as u64) << 12] { h = (h ^ x).wrapping_mul(0x100000001b3); h ^= h >> 29; }
            };
            for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); eat(&mut o, run); } }
            p.flush(&mut o);
            eat(&mut o, run);
            println!("{} {} {n} points {h:016x}, {left} in steps", f.rsplit('/').next().unwrap(), if alone { "load alone" } else { "normal" });
        }
    }
}
