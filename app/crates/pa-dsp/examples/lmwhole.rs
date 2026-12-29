//! A load that comes on inside the correction must come out whole: `mA` more in MID from 10 to 40 and 200 to 300 points behind each LOW to MID, and
//! `uA` more in LOW from 40 to 140 points behind each MID to LOW. lmwhole <raw.bin> <mA> <uA>
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, Frame};
fn main() {
    let a: Vec<String> = std::env::args().collect(); let d = std::fs::read(&a[1]).unwrap(); let (ma, ua): (f64, f64) = (a[2].parse().unwrap(), a[3].parse().unwrap());
    // 40 V/A in MID, 4000 in LOW. The time since the change counts in samples of the current.
    let (km, kl) = ((ma * 1e-3 * 40.0 / 2.5 * 65536.0).round() as u32, (ua * 1e-6 * 4000.0 / 2.5 * 65536.0).round() as u32);
    let run = |on: bool| -> (Vec<Point>, Vec<(u64, u8)>) {
        let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new()); let (mut was, mut n) = (9u8, 0u32); let mut marks = vec![];
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
            let per = if f.hdr.sps == 1_000_000 { 2 } else { 1 };
            let codes: Vec<u16> = (0..f.hdr.count as usize).map(|i| { let c = f.code(i); let ch = f.flags[i] & 7; if ch > 1 { if ch == 2 { was = 2; } return c; } if ch != was { was = ch; n = 0; } n += 1; let k = n / per;
                if on && c >= 107 && c < 60000 { if ch == 1 && ((10..40).contains(&k) || (200..300).contains(&k)) { return (c as u32 + km).min(65000) as u16; } if ch == 0 && (40..140).contains(&k) { return (c as u32 + kl).min(65000) as u16; } } c }).collect();
            let by: Vec<u8> = codes.iter().flat_map(|c| c.to_le_bytes()).collect(); marks.push((0, 0));
            p.push_frame(&Frame { hdr: f.hdr, codes: &by, flags: f.flags, logic: f.logic, taken: f.taken }, &mut o); v.append(&mut o);
        } }
        p.flush(&mut o); v.append(&mut o); (v, marks)
    };
    let (x, y) = (run(false).0, run(true).0); assert_eq!(x.len(), y.len());
    for (r, want, from, to) in [(1u8, ma * 1e-3, 18, 38), (1, ma * 1e-3, 212, 290), (0, ua * 1e-6, 46, 130)] {
        let (mut last, mut n, mut all) = (0usize, 0, vec![]);
        for k in 1..x.len() { if x[k].range == r && x[k - 1].range != r && x[k - 1].range < 2 { last = k; n += 1; }
            if last > 0 && x[k].range == r && (from..to).contains(&(k - last)) && x[k].volts > 3.0 && x[k..].iter().take(20).all(|q| q.range == r) { all.push((y[k].amps - x[k].amps) / want * 100.0); } }
        if all.is_empty() { continue; } all.sort_by(f64::total_cmp); let q = |f: f64| all[((all.len() - 1) as f64 * f) as usize];
        println!("{} {}: {n} changes, {} samples; of the load came out: 1 % {:.2} %, 10 % {:.2}, half {:.2}, 90 % {:.2}, 99 % {:.2}", a[1].rsplit('/').next().unwrap(), if r == 1 { "MID" } else { "LOW" }, all.len(), q(0.01), q(0.1), q(0.5), q(0.9), q(0.99));
    }
}
