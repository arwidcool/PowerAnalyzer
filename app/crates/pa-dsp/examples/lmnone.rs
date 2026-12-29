//! LOW to MID with nothing connected, by single readings 1 us apart: one fixed shape for each OUT+, and what is left of the largest one. lmnone <fit,..> <score,..> [print]
use pa_dsp::pair::{pause_before, Slot};
use pa_dsp::{Pairer, Point};
use pa_proto::{Channel, Decoder, SampleState, F_SLOPE};
struct E { low: f64, v: f64, y: Vec<(f64, f64)>, z: Vec<(f64, f64)>, at: f64 }
fn read(n: &str) -> Vec<E> {
    let d = std::fs::read(n).unwrap(); let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), Vec::<Point>::new()); let mut cur: Vec<(u64, u8, f64)> = vec![]; let mut vol: Vec<(u64, f64)> = vec![];
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(mut f) = de.next_frame() { f.hdr.flags &= !F_SLOPE; let mut at = p.data_time(&f.hdr); let slot = Slot::of(&f.hdr).0; p.push_frame(&f, &mut o); o.clear(); let conv = p.conv; let lv = vol.last().map_or(3.3, |v| v.1);
        for k in 0..f.hdr.count as usize { at += pause_before(&f.hdr, f.flags, k); let fl = f.flags[k]; let c = f.code(k); if SampleState::from_flag(fl) == SampleState::Valid { match Channel::from_flag(fl) { Channel::Volt => vol.push((at, conv.volts(c))), Channel::Low => cur.push((at, 0, if c < 107 { f64::NAN } else { conv.amps(Channel::Low, c, lv).unwrap_or(0.0) * 1e6 })), Channel::Mid => cur.push((at, 1, if c < 107 { f64::NAN } else { conv.amps(Channel::Mid, c, lv).unwrap_or(0.0) * 1e6 })), Channel::High => cur.push((at, 2, 0.0)), _ => {} } } at += slot; } } }
    let mut out = vec![]; let vm = |a: u64, b: u64| { let i = vol.partition_point(|v| v.0 < a); let w: Vec<f64> = vol[i..].iter().take_while(|v| v.0 < b).map(|v| v.1).collect(); w.iter().sum::<f64>() / w.len().max(1) as f64 };
    for k in 700..cur.len().saturating_sub(1500) { if cur[k - 1].1 != 0 || cur[k].1 != 1 || cur[k - 80..k].iter().any(|c| c.1 != 0) || cur[k..k + 60].iter().any(|c| c.1 != 1) { continue; }
        let t0 = cur[k].0; let low = cur[k - 12..k].iter().map(|c| c.2).sum::<f64>() / 12.0; if !(low > -15.0 && low < 60.0) { continue; } let v = vm(t0 - 260, t0 - 20); if v < 3.0 || (vm(t0 - 2000, t0 - 1000) - v).abs() > 3e-3 || (vm(t0 + 5000, t0 + 7000) - v).abs() > 6e-3 { continue; }
        let mut j = k; let mut run = 0; let mut again = None; while j < k + 900 && cur[j].1 == 1 { if cur[j].2.is_nan() { run += 1; } else { if run >= 16 && cur[j].0 > t0 + 200 && cur[j].0 < t0 + 2700 { again = Some(j); } run = 0; } j += 1; }
        if j < k + 900 { continue; } let later: Vec<f64> = cur[k + 1000..k + 1400].iter().filter(|c| c.1 == 1 && c.2.is_finite()).map(|c| c.2).collect(); if later.len() < 200 { continue; } let base = later.iter().sum::<f64>() / later.len() as f64;
        out.push(E { low, v, at: again.map_or(0.0, |a| (cur[a].0 - t0) as f64 / 4.0), y: cur[k..k + 160].iter().filter(|c| c.2.is_finite()).map(|c| ((c.0 - t0) as f64 / 4.0, c.2 - base)).collect(), z: again.map_or(vec![], |a| cur[a..a + 330].iter().filter(|c| c.2.is_finite()).map(|c| ((c.0 - cur[a].0) as f64 / 4.0, c.2 - base)).collect()) }); }
    out
}
const VS: [f64; 6] = [3.3, 4., 5., 8., 12., 15.];
fn med(mut x: Vec<f64>) -> f64 { if x.is_empty() { return f64::NAN; } x.sort_by(f64::total_cmp); x[x.len() / 2] }
fn main() {
    let a: Vec<Vec<E>> = std::env::args().skip(1).take(2).map(|l| l.split(',').flat_map(read).collect()).collect(); let print = std::env::args().nth(3).is_some();
    for (n, s) in a.iter().enumerate() { println!("set {n}: {} changes; by OUT+: {:?}; reads again after us {:?}", s.len(), VS.iter().map(|v| s.iter().filter(|e| (e.v - v).abs() < 0.3).count()).collect::<Vec<_>>(), VS.iter().map(|v| med(s.iter().filter(|e| (e.v - v).abs() < 0.3 && e.at > 0.0).map(|e| e.at).collect())).collect::<Vec<_>>()); }
    for (what, grid) in [("way up", (0..60).chain((60..160).step_by(5)).map(|x| x as f64).collect::<Vec<f64>>()), ("swing", (0..40).chain((40..330).step_by(10)).map(|x| x as f64).collect())] {
        let up = what == "way up"; let of = |e: &E| -> Vec<(f64, f64)> { if up { e.y.clone() } else { e.z.clone() } };
        let tab: Vec<Vec<f64>> = VS.iter().map(|v| grid.iter().enumerate().map(|(k, g)| { let hw = if k + 1 < grid.len() { (grid[k + 1] - g) / 2.0 } else { 5.0 }; med(a[0].iter().filter(|e| (e.v - v).abs() < 0.3).flat_map(|e| of(e).into_iter().filter(|p| (p.0 - g).abs() <= hw.max(0.5)).map(|p| p.1).collect::<Vec<_>>()).collect()) }).collect()).collect();
        let at = |e: &E, t: f64| { let i = VS.iter().rposition(|l| *l <= e.v + 0.05).unwrap_or(0).min(4); let u = ((e.v - VS[i]) / (VS[i + 1] - VS[i])).clamp(0.0, 1.0); let k = grid.partition_point(|g| *g <= t).clamp(1, grid.len() - 1) - 1; let w = ((t - grid[k]) / (grid[k + 1] - grid[k])).clamp(0.0, 1.0); let r = |i: usize| { let f = |x: f64| if x.is_finite() { x } else { 0.0 }; f(tab[i][k]) * (1.0 - w) + f(tab[i][k + 1]) * w }; r(i) * (1.0 - u) + r(i + 1) * u };
        println!("== {what}"); for (n, s) in a.iter().enumerate() { for (x, y) in [(0.0, 2.0), (2.0, 10.0), (10.0, 40.0), (40.0, 120.0), (120.0, 330.0)] {
            let mut one = vec![]; let mut was = vec![]; for e in s.iter() { let z = of(e); let d = if up || z.is_empty() { 0.0 } else { (-8..=8).map(|q| q as f64 / 4.0).min_by(|p, q| { let l = |d: f64| { let r: Vec<f64> = z.iter().filter(|p| p.0 >= 2.0 && p.0 < 14.0).map(|p| p.1 - at(e, p.0 + d)).collect(); let m = r.iter().sum::<f64>() / r.len().max(1) as f64; r.iter().map(|x| (x - m).powi(2)).sum::<f64>() }; l(*p).total_cmp(&l(*q)) }).unwrap() };
                let r: Vec<(f64, f64)> = z.iter().filter(|p| p.0 >= x && p.0 < y).map(|p| (p.1, p.1 - at(e, p.0 + d))).collect(); if r.is_empty() { continue; } one.push(r.iter().fold(0f64, |m, x| m.max(x.1.abs()))); was.push(r.iter().fold(0f64, |m, x| m.max(x.0.abs()))); }
            if one.is_empty() { continue; } one.sort_by(f64::total_cmp); was.sort_by(f64::total_cmp); let l = one.len() - 1; println!("set {n} {x:3.0} to {y:3.0} us n{:4}: largest reading before {:5.0} {:5.0}, left {:5.0} middle {:5.0} worst", l + 1, was[l / 2], was[l], one[l / 2], one[l]); } }
        if print { for r in &tab { println!("[{}],", r.iter().map(|x| format!("{:.0}., ", if x.is_finite() { *x } else { 0.0 })).collect::<String>().replace("-0.,", "0.,")); } } }
    let _ = a.iter().flatten().map(|e| e.low).sum::<f64>();
}
