//! Marks frames of a raw record as away from the posts, in blocks of 7 every 50, and compares: 0 V in them, every current the
//! same to the last bit, every voltage outside the same.   away <raw.bin>...
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, F_AWAY};

fn read(d: &[u8], mark: bool) -> (Vec<Point>, Vec<(u64, u64)>, u64) {
    let (mut de, mut p, mut o, mut n, mut away) = (Decoder::new(), Pairer::default(), vec![], 0usize, vec![]);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let mut hdr = f.hdr;
            let on = n % 50 >= 43 && hdr.count > 0;
            n += 1;
            if on && mark {
                hdr.flags |= F_AWAY;
            }
            let from = p.data_time(&hdr);
            p.push_frame(&pa_proto::Frame { hdr, codes: f.codes, flags: f.flags, logic: f.logic, notes: f.notes }, &mut o);
            if on {
                away.push((from / 10, p.position().1.saturating_sub(1) / 10));
            }
        }
    }
    p.flush(&mut o);
    (o, away, p.gap_points)
}

fn main() {
    for a in std::env::args().skip(1) {
        let d = std::fs::read(&a).unwrap();
        let ((x, away, gx), (y, _, gy)) = (read(&d, false), read(&d, true));
        assert_eq!(x.len(), y.len());
        let (mut k, mut zero, mut bad_v, mut bad_a, mut bad_s, mut fill) = (0, 0u64, 0u64, 0u64, 0u64, 0u64);
        for (p, q) in x.iter().zip(&y) {
            while k < away.len() && away[k].1 < q.t {
                k += 1;
            }
            let inside = k < away.len() && q.t >= away[k].0;
            bad_s += ((p.t, p.range, p.ok, p.skip, p.v_only, p.cause) != (q.t, q.range, q.ok, q.skip, q.v_only, q.cause)) as u64;
            if inside {
                zero += 1;
                bad_v += (q.volts != 0.0) as u64;
            } else if q.skip {
                fill += (p.volts != q.volts) as u64;
            } else {
                bad_v += (p.volts.to_bits() != q.volts.to_bits()) as u64;
            }
            bad_a += (q.ok && p.amps.to_bits() != q.amps.to_bits()) as u64;
        }
        println!("{}: {} points, {zero} at 0 V in {} marked frames; wrong: volts {bad_v}, current {bad_a}, state {bad_s}; gap points {gx} {gy}; short pauses at an edge filled from one side {fill}", a.rsplit('/').next().unwrap(), x.len(), away.len());
    }
}
