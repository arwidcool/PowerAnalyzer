//! Writes a record of the old sample order in the new one: same times, currents repeated, half the voltage readings.
//!   reorder <raw.bin> <out.bin>     (and <out.bin>.ev from <raw.bin>.ev)
use pa_dsp::{pair::{pause_before, POINT}, Pairer};
use pa_proto::Decoder;
use std::io::Write;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let mut w = std::io::BufWriter::new(std::fs::File::create(&a[2]).unwrap());
    let (mut de, mut p, mut num, mut old, mut new, mut map) = (Decoder::new(), Pairer::default(), 0u32, 0u64, 0u64, vec![(0u64, 0u64)]);
    let (mut at4, mut rng) = (0u64, 0u8);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            old += f.hdr.frame_bytes as u64;
            if f.hdr.count == 0 { continue; }
            let from = p.data_time(&f.hdr);
            p.skip_frame(&f);
            let to = p.position().1;
            let p0 = from / POINT;
            let n = (to / POINT - p0 + 2) as usize;
            let (mut i, mut v) = (vec![(30_000u16, 0xffu8); n], vec![(0u16, 0x13u8); n]);
            let mut at = from;
            for k in 0..f.hdr.count as usize {
                at += pause_before(&f.hdr, f.flags, k);
                let s = (at / POINT - p0) as usize;
                if f.flags[k] & 7 == 3 { v[s] = (f.code(k), f.flags[k]) } else { i[s] = (f.code(k), f.flags[k]) }
                at += 5;
            }
            // A pause keeps the range before it.
            for x in i.iter_mut() { if x.1 == 0xff { x.1 = 0x10 | rng } else if x.1 & 7 < 3 { rng = x.1 & 7 } }
            let start = if f.hdr.lost_gap > 0 || at4 == 0 { from.div_ceil(4) * 4 } else { at4 };
            let (mut codes, mut flags, mut t, first) = (Vec::new(), Vec::new(), start, num);
            while t < to {
                let s = (t / POINT - p0) as usize;
                let (c, fl) = if matches!(num % 10, 1 | 5) { v[s] } else { i[s] };
                codes.push(c); flags.push(fl); num = num.wrapping_add(1); t += 4;
            }
            let lost = if f.hdr.lost_gap > 0 { ((start - at4) / 4) as u32 } else { 0 };
            at4 = t;
            let b = pa_proto::encode_frame(&pa_proto::Header { sps: 1_000_000, first, lost_gap: lost, ..f.hdr }, &codes, &flags);
            w.write_all(&b).unwrap();
            new += b.len() as u64;
            map.push((old, new));
        }
    }
    let Ok(ev) = std::fs::read_to_string(format!("{}.ev", a[1])) else { return };
    let o: String = ev.lines().map(|l| {
        let mut w: Vec<String> = l.split_whitespace().map(String::from).collect();
        if let Some(b) = w.get(1).and_then(|x| x.parse::<u64>().ok()) { w[1] = map[map.partition_point(|m| m.0 <= b) - 1].1.to_string(); }
        w.join(" ") + "\n"
    }).collect();
    std::fs::write(format!("{}.ev", a[2]), o).unwrap();
}
