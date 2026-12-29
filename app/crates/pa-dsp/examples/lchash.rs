//! One number over every bit of every point of a record, for old and new builds. lchash <record>..
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() { for f in std::env::args().skip(1) { let d = std::fs::read(&f).unwrap(); for plain in [false, true] { let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]); p.plain = plain; let (mut h, mut n) = (0xcbf29ce484222325u64, 0u64);
    let mut eat = |o: &mut Vec<pa_dsp::Point>| for q in o.drain(..) { n += 1; for x in [q.t, q.amps.to_bits(), q.volts.to_bits(), q.watts.to_bits(), q.range as u64 | (q.ok as u64) << 8 | (q.skip as u64) << 9 | (q.v_only as u64) << 10 | (q.own as u64) << 11 | (q.cause as u64) << 12] { h = (h ^ x).wrapping_mul(0x100000001b3); h ^= h >> 29; } };
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); eat(&mut o); } } p.flush(&mut o); eat(&mut o); println!("{} {} {n} {h:016x} gaps {}", f.rsplit('/').next().unwrap(), if plain { "measured" } else { "shown" }, p.gap_points); } } }
