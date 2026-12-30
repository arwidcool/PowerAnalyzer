//! What the unit's own readings leave in that the web app takes off, outside of a move of the output: devmeas <raw.bin> [ms, 100]
//! A reading of the unit is the mean of its own samples less the capacitor by OUT+ at its two ends (firmware board/CapRead.h). The web app's is
//! the mean of its points over the same time. Every reading: the largest difference up and down with the time, and what happened in it.
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, F_MOVE};

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let ms: f64 = a.get(2).map_or(100.0, |x| x.parse().unwrap());
    let n = (ms * 400.0) as usize;
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut web, mut raw) = (Decoder::new(), Pairer::default(), Pairer::default());
    raw.plain = true;
    let (mut w, mut r, mut moves) = (Vec::<Point>::new(), Vec::<Point>::new(), Vec::<(u64, u64)>::new());
    for b in d.chunks(1 << 20) {
        de.feed(b);
        while let Some(f) = de.next_frame() {
            if f.hdr.flags & F_MOVE != 0 {
                let t = web.frame_time(&f.hdr).0;
                moves.push((t.saturating_sub(400), t + 1300));
            }
            web.push_frame(&f, &mut w);
            raw.push_frame(&f, &mut r);
        }
    }
    web.flush(&mut w);
    raw.flush(&mut r);
    // One reading after the other. OUT+ at an end is from 4 ms on both sides of it, as the unit has it.
    let volt = |k: usize| {
        let q = &r[k.saturating_sub(1600)..(k + 1600).min(r.len())];
        q.iter().map(|p| p.volts).sum::<f64>() / q.len() as f64
    };
    let cap = 44.0e-6;
    let (mut all, mut skipped, mut changes_max) = (0, 0, 0);
    let mut list: Vec<(f64, usize, usize, f64, f64)> = vec![];
    for k in (1600..w.len().saturating_sub(n + 1600)).step_by(n) {
        let (t0, t1) = (w[k].t, w[k + n].t);
        all += 1;
        let i = moves.partition_point(|m| m.1 < t0);
        if moves.get(i).is_some_and(|m| m.0 <= t1) || w[k..k + n].iter().zip(&r[k..k + n]).any(|(x, y)| !x.ok || !y.ok || x.t != y.t) {
            skipped += 1;
            continue;
        }
        let m = |p: &[Point]| p.iter().map(|p| p.amps).sum::<f64>() / n as f64;
        let (app, plain) = (m(&w[k..k + n]), m(&r[k..k + n]));
        let unit = plain - cap * (volt(k + n) - volt(k)) / (n as f64 * 2.5e-6);
        let ch = w[k..k + n].windows(2).filter(|q| q[0].range != q[1].range).count();
        changes_max = changes_max.max(ch);
        list.push((unit - app, k, ch, app, unit));
    }
    let name = a[1].rsplit(['/', '\\']).next().unwrap();
    println!("{name}: readings of {ms} ms, {all}, of them {skipped} in a move or without a value");
    for (what, sel) in [("without a range change", 0), ("with range changes", 1)] {
        let v: Vec<_> = list.iter().filter(|x| (x.2 > 0) as usize == sel).collect();
        let (Some(hi), Some(lo)) = (v.iter().max_by(|a, b| a.0.total_cmp(&b.0)), v.iter().min_by(|a, b| a.0.total_cmp(&b.0))) else { continue };
        for (s, x) in [("over", hi), ("under", lo)] {
            println!("  {what} ({}): unit {s} the app by {:9.3} uA at {:.4} s, {} changes in it, app {:.3} uA", v.len(), x.0 * 1e6, w[x.1].t as f64 * 2.5e-6, x.2, x.3 * 1e6);
        }
    }
}
