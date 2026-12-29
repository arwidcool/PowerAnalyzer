//! Where things are in a record: runs of a range, marked moves, logic edges. lcdump <record> [from s] [to s]
use pa_dsp::Pairer;
use pa_proto::{Decoder, F_MOVE};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    p.plain = true;
    let (from, to): (f64, f64) = (a.get(2).map_or(0.0, |x| x.parse().unwrap()), a.get(3).map_or(1e9, |x| x.parse().unwrap()));
    let (mut mv, mut fx, mut mask, mut was) = (false, None, None, None::<u8>);
    let mut n = 0u64;
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let at = p.data_time(&f.hdr);
            let s = at as f64 / 4e6;
            let inn = s >= from && s < to;
            let m = f.hdr.flags & F_MOVE != 0;
            if m != mv && inn { println!("{s:9.5} move {m} at {}", f.hdr.move_at); }
            mv = m;
            if f.hdr.move_at != 0 && inn { println!("{s:9.5} move_at {:x}", f.hdr.move_at); }
            let l = f.hdr.lag & 0x80 != 0;
            if fx != Some(l) && inn { println!("{s:9.5} fixed {l} sps {} count {} slope {}", f.hdr.sps, f.hdr.count, f.hdr.flags & 8 != 0); fx = Some(l); }
            if mask != Some(f.hdr.logic_mask()) && inn { println!("{s:9.5} logic mask {:x}", f.hdr.logic_mask()); mask = Some(f.hdr.logic_mask()); }
            for (t, b) in pa_dsp::pair::logic_points(&f, at) { if was != Some(b) { if inn && n < 400 { println!("{:11.6} logic {b:08b}", t as f64 / 4e5); n += 1; } was = Some(b); } }
            p.push_frame(&f, &mut o);
            o.clear();
        }
    }
    println!("cap {} slope {}", p.conv.cal.cap_f, p.conv.cal.slope);
}
