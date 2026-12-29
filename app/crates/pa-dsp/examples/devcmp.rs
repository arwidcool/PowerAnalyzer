//! The unit's correction against the page's, every single point, on a raw record and what test/swap_test.cpp made of it.
//! devcmp <raw.bin> <dev.bin> [show N]
//! 1 page on the raw record against page on the unit's frames. 2 samples the unit changed, by the time from a change.
//! 3 codes as measured from the notes against the raw record, bit for bit, and the page's plain view of both.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
use std::collections::HashMap;

fn points(d: &[u8], plain: bool) -> Vec<Point> {
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::new());
    p.plain = plain;
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            p.push_frame(&f, &mut o);
            v.append(&mut o);
        }
    }
    p.flush(&mut o);
    v.append(&mut o);
    v
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (raw, dev) = (std::fs::read(&a[1]).unwrap(), std::fs::read(&a[2]).unwrap());
    let show: usize = a.get(3).map_or(6, |x| x.parse().unwrap());
    let name = a[1].rsplit(['/', '\\']).next().unwrap();
    // 3 and 2: frame by frame.
    let mut orig: HashMap<(u32, u32), Vec<u16>> = HashMap::new();
    let mut de = Decoder::new();
    for c in raw.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            if f.hdr.count != 0 {
                orig.insert((f.hdr.run, f.hdr.seq), (0..f.hdr.count as usize).map(|k| f.code(k)).collect());
            }
        }
    }
    let (mut de, mut samples, mut changed, mut back_wrong, mut frames, mut notes, mut floor) = (Decoder::new(), 0u64, 0u64, 0u64, 0u64, 0u64, 0u64);
    let mut inside = 0u64;
    for c in dev.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            if f.hdr.count == 0 {
                continue;
            }
            frames += 1;
            let was = &orig[&(f.hdr.run, f.hdr.seq)];
            let back = pa_dsp::devswap::add_back(&f);
            let cover: Vec<(i64, i64, u8)> = pa_dsp::devswap::notes(f.notes).map(|n| (n.at as i64, n.at as i64 + n.len as i64, if n.kind == 1 { 0 } else { 1 })).collect();
            notes += cover.len() as u64;
            for k in 0..f.hdr.count as usize {
                samples += 1;
                let (w, now) = (was[k], f.code(k));
                if w != now {
                    changed += 1;
                    inside += cover.iter().any(|n| (n.0..n.1).contains(&(k as i64)) && f.flags[k] & 7 == n.2 && f.flags[k] & 0x30 == 0) as u64;
                    floor += (w < 107 || now < 107) as u64;
                }
                back_wrong += (u16::from_le_bytes([back[2 * k], back[2 * k + 1]]) != w) as u64;
            }
        }
    }
    println!("{name}: {frames} frames, {samples} samples, {changed} changed by the unit ({inside} of them in a note's window, of its channel; {floor} under 107 before or after), {notes} notes");
    println!("  codes as measured from the notes: {back_wrong} samples not as in the raw record");
    // 1: what the page draws.
    let (web, on) = std::thread::scope(|s| {
        let h = s.spawn(|| points(&raw, false));
        (h.join().unwrap(), points(&dev, false))
    });
    let (mea, plain) = (points(&raw, true), points(&dev, true));
    assert_eq!(web.len(), on.len());
    let same = mea.iter().zip(&plain).all(|(x, y)| x.t == y.t && x.ok == y.ok && x.amps.to_bits() == y.amps.to_bits() && x.volts.to_bits() == y.volts.to_bits());
    println!("  plain view of both: {}", if same { "bit the same" } else { "DIFFERS" });
    // Changes between LOW and MID.
    let sw: Vec<u64> = (1..web.len()).filter(|&k| web[k].range != web[k - 1].range && web[k].range < 2 && web[k - 1].range < 2).map(|k| web[k].t).collect();
    let near = |t: u64| {
        let i = sw.partition_point(|&s| s <= t);
        let b = i.checked_sub(1).map_or(u64::MAX, |i| t - sw[i]);
        let f = sw.get(i).map_or(u64::MAX, |s| s - t);
        if f < b { -(f as i64) } else { b.min(1 << 40) as i64 }
    };
    // One code: LOW 9.54 nA, MID 0.954 uA.
    let code = |r: u8| [0.009537e-6, 0.9537e-6, 95.37e-6][r as usize];
    let (mut n_web, mut n_dev, mut over, mut far) = (0u64, 0u64, [0u64; 4], vec![]);
    let mut worst = [(0.0f64, 0usize); 3];
    for (k, ((w, d), m)) in web.iter().zip(&on).zip(&mea).enumerate() {
        assert!(w.t == d.t && w.range == d.range, "points differ at {k}: {w:?} {d:?}");
        if !w.ok || !d.ok {
            continue;
        }
        n_web += ((w.amps - m.amps).abs() > 1e-12) as u64;
        n_dev += ((d.amps - m.amps).abs() > 1e-12) as u64;
        let x = (w.amps - d.amps).abs();
        let c = x / code(w.range);
        for (i, lim) in [1.0, 2.0, 8.0, 64.0].iter().enumerate() {
            over[i] += (c > *lim) as u64;
        }
        if x > worst[w.range as usize].0 {
            worst[w.range as usize] = (x, k);
        }
        if c > 2.0 {
            far.push((x, k));
        }
    }
    println!("  {} points, {} changes. taken off by the page on {n_web}, by the unit (with the page's own steps) on {n_dev}", web.len(), sw.len());
    println!("  web against unit: over 1, 2, 8, 64 codes: {over:?}");
    for (r, w) in worst.iter().enumerate().take(2) {
        let (x, k) = *w;
        println!("    largest in {}: {:.4} uA at point {k} ({:.5} s, {} points from the change)", ["LOW", "MID"][r], x * 1e6, web[k].t as f64 * 2.5e-6, near(web[k].t));
    }
    far.sort_by(|a, b| b.0.total_cmp(&a.0));
    for &(x, k) in far.iter().take(show) {
        println!("    {:.5} s {} range {}: raw {:.1} web {:.1} unit {:.1} uA ({x:.2e}), {} points from the change", web[k].t as f64 * 2.5e-6, k, web[k].range, mea[k].amps * 1e6, web[k].amps * 1e6, on[k].amps * 1e6, near(web[k].t));
    }
}
