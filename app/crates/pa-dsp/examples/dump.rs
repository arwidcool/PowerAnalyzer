//! One hash of every point of a raw record, so two builds can be compared.
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    for a in std::env::args().skip(1) {
        let d = std::fs::read(&a).unwrap();
        let (mut de, mut p, mut o, mut h, mut n) = (Decoder::new(), Pairer::default(), vec![], 0xcbf29ce484222325u64, 0u64);
        let mut eat = |o: &mut Vec<pa_dsp::Point>| for q in o.drain(..) {
            for x in [q.t, q.amps.to_bits(), q.volts.to_bits(), q.range as u64, q.ok as u64 | (q.skip as u64) << 1 | (q.v_only as u64) << 2] { h = (h ^ x).wrapping_mul(0x100000001b3); }
            n += 1;
        };
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); eat(&mut o); } }
        p.flush(&mut o); eat(&mut o);
        println!("{} {n} {h:016x}", a.rsplit('/').next().unwrap());
    }
}
