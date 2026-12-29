//! LOW to MID in Auto: does the firmware's estimate of the load behind the recharge say HIGH? Its rule on two samples, and one over `n` pairs. lmover <record> <limit mA> <n pairs> [list]
use pa_dsp::pair::{pause_before, Slot};
use pa_dsp::{Pairer, Point};
use pa_proto::{Channel, Decoder, SampleState};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let (lim, n): (f64, usize) = (a[2].parse().unwrap(), a[3].parse().unwrap());
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), Vec::<Point>::new());
    // Every current reading as the unit has it: time in 0.25 us, range, mA.
    let mut c: Vec<(u64, u8, f64)> = vec![];
    for b in d.chunks(1 << 20) {
        de.feed(b);
        while let Some(f) = de.next_frame() {
            let mut at = p.data_time(&f.hdr);
            let slot = Slot::of(&f.hdr).0;
            p.push_frame(&f, &mut o);
            o.clear();
            for k in 0..f.hdr.count as usize {
                at += pause_before(&f.hdr, f.flags, k);
                if SampleState::from_flag(f.flags[k]) == SampleState::Valid {
                    let r = match Channel::from_flag(f.flags[k]) { Channel::Low => 0, Channel::Mid => 1, Channel::High => 2, _ => 9 };
                    if r < 9 { c.push((at, r, p.conv.amps(Channel::from_flag(f.flags[k]), f.code(k), 4.2).unwrap_or(0.0) * 1e3)); }
                }
                at += slot;
            }
        }
    }
    let (mut all, mut went, mut old, mut both, mut new, mut sub, mut top, mut late) = (0, 0, 0, 0, 0, 0, f64::MIN, vec![]);
    for k in 40..c.len().saturating_sub(300) {
        if c[k - 1].1 != 0 || c[k].1 != 1 { continue; }
        all += 1;
        let e = (k..k + 200).find(|&i| c[i].1 != 1).unwrap_or(k + 200);
        let high = c[e].1 == 2 && c[e].0 - c[k].0 < 800;
        went += high as u32;
        // Without the unit's own change the readings end there: judged up to it.
        let v: Vec<f64> = c[k..e].iter().map(|x| x.2).collect();
        let (mut x, mut y, mut z, mut most) = (None, None, None, f64::MIN);
        // What the recharge must be: LOW's current before the change through MID's shunt, 86 times, gone with 41 us (swap.rs, 400 uA).
        let lo = c[k - 4..k - 1].iter().map(|q| q.2).fold(0.0, f64::max);
        for i in 1..v.len() {
            let known = v[i] - 86.0 * lo * (-((c[k + i].0 - c[k].0) as f64 / 4.0) / 41.0).exp();
            if i % 2 == 1 { most = most.max(known); if z.is_none() && known > lim { z = Some(i); } }
            if v[i] <= lim { break; }
            if x.is_none() && i % 2 == 1 && v[i] + 24.0 * (v[i] - v[i - 1]) * 2.0 / ((c[k + i].0 - c[k + i - 1].0) as f64 / 4.0) > lim { x = Some(i); }
            if y.is_none() && i % 2 == 1 && i >= 2 * n + 1 {
                let (q, r) = ((v[i] + v[i - 1]) / 2.0, (v[i - 2 * n] + v[i - 2 * n - 1]) / 2.0);
                let dt = (c[k + i].0 - c[k + i - 2 * n].0) as f64 / 4.0;
                if q + 48.0 * (q - r) / dt > lim { y = Some(i); }
            }
        }
        old += x.is_some() as u32; both += (x.is_some() && high) as u32; new += y.is_some() as u32; sub += z.is_some() as u32; top = top.max(most);
        if high || y.is_some() { let q = (0..k).rev().take(400000).find(|&i| c[i].1 != 0).unwrap_or(0); let gap = (k + 1..e).map(|i| c[i].0 - c[i - 1].0).max().unwrap_or(0) as f64 / 4.0; late.push(format!("LOW for {:8.1} us, came from {}, longest pause {gap:4.1} us, MID {} | ", (c[k].0 - c[q].0) as f64 / 4.0, c[q].1, v.iter().map(|x| format!("{x:.1} ")).collect::<String>()) + &format!("{:10.5} s first {:5.1} mA, to HIGH {} after {:4.1} us with {:5.1} mA, two samples say HIGH at {:?}, {n} pairs at {:?}", (c[k].0 - c[0].0) as f64 / 4e6, v[0], high, (c[e].0 - c[k].0) as f64 / 4.0, v[v.len() - 1], x, y)); }
    }
    println!("{all} changes LOW to MID; the unit went on to HIGH within 0.2 ms in {went}; the rule of today says HIGH in {old}, {both} of them the same; over {n} pairs in {new}; with the known recharge taken off in {sub}, highest load it saw {top:.1} mA");
    if a.len() > 4 { for l in late.iter().take(40) { println!("{l}"); } }
}
