//! A load added to every MID reading of a record must come out whole: load <raw.bin>...
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn read(d: &[u8], add: f64) -> Vec<Point> {
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            if add == 0.0 { p.push_frame(&f, &mut o); continue; }
            // 40 V/A in MID, into a copy of the frame's bytes
            let k = (add * 40.0 / 2.5 * 65536.0).round() as u32;
            let codes: Vec<u16> = (0..f.hdr.count as usize).map(|i| { let c = f.code(i) as u32; (if f.flags[i] & 7 == 1 && c >= 107 { (c + k).min(65_000) } else { c }) as u16 }).collect();
            let by: Vec<u8> = codes.iter().flat_map(|c| c.to_le_bytes()).collect();
            let g = pa_proto::Frame { hdr: f.hdr, codes: &by, flags: f.flags, logic: f.logic, notes: f.notes };
            p.push_frame(&g, &mut o);
        }
    }
    p.flush(&mut o);
    o
}
fn main() {
    for a in std::env::args().skip(1) {
        let d = std::fs::read(&a).unwrap();
        let base = read(&d, 0.0);
        for add in [5e-3, 20e-3] {
            let y = read(&d, add);
            let (mut n, mut near, mut w, mut wn, mut other, mut since) = (0u64, 0u64, 0f64, 0f64, 0u64, 1000u32);
            let mut was = 0;
            for (p, q) in base.iter().zip(&y) {
                if p.range == 1 && was == 0 { since = 0 }
                was = p.range; since += 1;
                if !(p.ok && q.ok) { continue; }
                let e = q.amps - p.amps;
                if p.range == 1 { n += 1; w = w.max((e / add - 1.0).abs()); if since <= 30 { near += 1; wn = wn.max((e / add - 1.0).abs()); } }
                else if e.abs() > 1e-9 { other += 1; }
            }
            println!("{} +{:.0} mA: {n} MID points, largest error {:.3} %; first 75 us after LOW: {near} points, {:.3} %; other ranges changed {other}", a.rsplit('/').next().unwrap(), add * 1e3, w * 100.0, wn * 100.0);
        }
    }
}
