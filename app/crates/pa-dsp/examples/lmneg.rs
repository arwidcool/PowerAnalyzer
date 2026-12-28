//! The largest wrong samples of a record: under -0.3 mA, one a place, with the change of range before it: lmneg <raw.bin> [n]
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, F_SLOPE};
fn read(d: &[u8], plain: bool) -> Vec<Point> { let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new()); for c in d.chunks(1 << 20) { de.feed(c); while let Some(mut f) = de.next_frame() { if plain { f.hdr.flags &= !F_SLOPE; } p.push_frame(&f, &mut o); v.append(&mut o); } } p.flush(&mut o); v.append(&mut o); v }
fn main() {
    let a: Vec<String> = std::env::args().collect(); let d = std::fs::read(&a[1]).unwrap(); let n: usize = a.get(2).map_or(14, |x| x.parse().unwrap()); let (raw, v) = (read(&d, true), read(&d, false));
    let (mut k, mut last, mut from, mut all) = (1usize, 0usize, 9u8, vec![]);
    while k < v.len() { if v[k].range != v[k - 1].range { last = k; from = v[k - 1].range; }
        if v[k].ok && v[k].amps < -0.3e-3 { let (mut w, mut c, mut l2) = (k, 0, k); while l2 < v.len() && l2 < k + 400 { if v[l2].amps < v[w].amps { w = l2; } if v[l2].amps < -0.3e-3 { c += 1; } l2 += 1; } all.push((v[w].amps, w, last, from, c)); k += 400; continue; } k += 1; }
    println!("{} places, {} changes", all.len(), (1..v.len()).filter(|&k| v[k].range != v[k - 1].range).count()); let mut h = [0usize; 12]; for x in &all { let q = (x.1 as i64 - x.2 as i64).max(0) as usize / 40; h[q.min(11)] += 1; } println!("points behind the change before, by 40: {h:?}");
    all.sort_by(|a, b| a.0.total_cmp(&b.0)); for x in all.iter().take(n) { let low = raw[x.2.saturating_sub(6)..x.2].iter().map(|q| q.amps * 1e6).sum::<f64>() / 6.0; println!("{:9.4} s {:6.0} uA, {:5} behind {}>{} from {low:4.0} uA, {:3} samples: measured/shown {}", x.1 as f64 / 4e5, x.0 * 1e6, x.1 - x.2, x.3, v[x.2].range, x.4, (-4..6).map(|i| { let j = (x.1 as i64 + i) as usize; format!("{:.0}/{:.0} ", raw[j].amps * 1e6, v[j].amps * 1e6) }).collect::<String>()); }
}
