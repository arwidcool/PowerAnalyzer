//! A load that switches on and off every 3.7 ms, added to the raw MID samples of a record, ramps included, must come out whole:
//! loadstep <raw.bin> <mA>
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;

fn read(d: &[u8], add: f64) -> Vec<Point> {
    let (mut de, mut p, mut o, mut n) = (Decoder::new(), Pairer::default(), vec![], 0usize);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            // 40 V/A in MID, into a copy of the frame's bytes
            let k = (add * 40.0 / 2.5 * 65536.0).round() as u32;
            let by: Vec<u8> = (0..f.hdr.count as usize)
                .flat_map(|i| {
                    let c = f.code(i) as u32;
                    let on = (n + i) / 3700 % 2 == 1 && f.flags[i] & 7 == 1 && c >= 107;
                    ((if on { c + k } else { c }).min(65_535) as u16).to_le_bytes()
                })
                .collect();
            n += f.hdr.count as usize;
            p.push_frame(&pa_proto::Frame { hdr: f.hdr, codes: &by, flags: f.flags, logic: f.logic, notes: f.notes }, &mut o);
        }
    }
    p.flush(&mut o);
    o
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let add = a[2].parse::<f64>().unwrap() * 1e-3;
    let d = std::fs::read(&a[1]).unwrap();
    let (x, y) = (read(&d, 0.0), read(&d, add));
    // the gain of MID turns the added codes into this
    let (mut on, mut off, mut part, mut w, mut g) = (0u64, 0u64, 0u64, 0f64, vec![]);
    for (p, q) in x.iter().zip(&y).filter(|z| z.0.ok && z.1.ok && z.0.range == 1) {
        let e = q.amps - p.amps;
        if e > 0.98 * add { on += 1; g.push(e); } else if e.abs() < 0.02 * add { off += 1; w = w.max(e.abs()); } else { part += 1; }
    }
    g.sort_by(f64::total_cmp);
    println!("{} +{} mA: on {on} points, {:.4} to {:.4} mA; off {off} points, at most {:.6} uA; {part} points hold an edge (mean of its 1 to 3 samples)", a[1].rsplit('/').next().unwrap(), a[2], g[0] * 1e3, g[g.len() - 1] * 1e3, w * 1e6);
}
