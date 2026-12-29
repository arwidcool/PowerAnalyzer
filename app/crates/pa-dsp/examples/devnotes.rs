//! The notes of the frames around a point of a unit's record: devnotes <dev.bin> <point> [points around]
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (d, at): (Vec<u8>, u64) = (std::fs::read(&a[1]).unwrap(), a[2].parse().unwrap());
    let around: u64 = a.get(3).map_or(1200, |x| x.parse().unwrap());
    let (mut de, p) = (Decoder::new(), std::cell::RefCell::new(Pairer::default()));
    let mut o = vec![];
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let (from, _) = p.borrow().frame_time(&f.hdr);
            p.borrow_mut().push_frame(&f, &mut o);
            o.clear();
            if from + 820 + around > at && from < at + around {
                println!("frame at point {from} first {} relays {:x} {:x} seq {} lag {:02x} flags {:04x} move {} notes {}", f.hdr.first, f.hdr.relays, f.hdr.relays, f.hdr.seq, f.hdr.lag, f.hdr.flags, f.hdr.move_at, f.notes.len() / 20);
                for n in pa_dsp::devswap::notes(f.notes) {
                    println!("    kind {} at {} (point about {}) len {} again {} began {} off {} amps {:.1} volts {}", n.kind, n.at, from as i64 + n.at as i64 * 2 / 5, n.len, n.again, n.began, n.off, n.amps as f64 / 16.0, n.volts);
                }
            }
        }
    }
}
