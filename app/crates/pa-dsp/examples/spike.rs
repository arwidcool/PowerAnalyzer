//! A real spike put on MID's edge: `mA` more in one single reading, `at` us behind the return, in every change of a record. How much more is drawn there, summed over the points. spike <record> <mA> <at>
use pa_dsp::{pair::pause_before, Pairer, Point}; use pa_proto::*;
fn main() { let a: Vec<String> = std::env::args().collect(); let (ma, us): (f64, u64) = (a[2].parse().unwrap(), a[3].parse().unwrap()); let d = std::fs::read(&a[1]).unwrap();
 let mut hit: Vec<u64> = vec![]; // time of each reading to raise
 { let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]); let (mut was, mut far, mut off, mut t0, mut came, mut want) = (Channel::High, 0, 0, 0u64, 0u64, None::<u64>); let mut times: Vec<u64> = vec![];
  for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { let mut at = p.data_time(&f.hdr); p.push_frame(&f, &mut o); o.clear();
   for j in 0..f.hdr.count as usize { at += pause_before(&f.hdr, f.flags, j); let ch = Channel::from_flag(f.flags[j]);
    if matches!(ch, Channel::Low | Channel::Mid | Channel::High) { if ch == Channel::Mid { if was == Channel::Low { t0 = at; far = 0; off = 0; } times.push(at); if times.len() > 64 { times.remove(0); } if f.code(j) < 107 { far = if off >= 3 { 1 } else { far + 1 }; off = 0; } else { if off == 0 { came = at; } off += 1; if off == 3 && far >= 16 && t0 > 0 && (60..2700).contains(&(came - t0)) { want = Some(came + us * 4); } } } was = ch; }
    if let Some(w) = want.filter(|w| at >= *w + 8) { if let Some(x) = times.iter().find(|x| **x >= w && **x < w + 8) { hit.push(*x); } want = None; } at += 4; } } } }
 let run = |on: bool| { let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]); let (mut k, mut out, mut n) = (0, vec![(0.0f64, f64::MIN); hit.len()], 0); let mut by = vec![];
  let mut take = |o: &mut Vec<Point>| for q in o.drain(..) { while n < hit.len() && q.t * 10 > hit[n] + 100 { n += 1; } if n < hit.len() && q.ok && q.range == 1 && q.t * 10 + 40 > hit[n] && q.t * 10 < hit[n] + 60 { out[n].0 += q.amps * 1e3; out[n].1 = out[n].1.max(q.amps * 1e3); } };
  for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { let mut at = p.data_time(&f.hdr); by.clear(); by.extend_from_slice(f.codes);
   if on { for j in 0..f.hdr.count as usize { at += pause_before(&f.hdr, f.flags, j); while k < hit.len() && hit[k] < at { k += 1; } if k < hit.len() && hit[k] == at { let x = (f.code(j) as f64 + ma * 1020.2).round().clamp(0.0, 65535.0) as u16; by[2 * j..2 * j + 2].copy_from_slice(&x.to_le_bytes()); } at += 4; } }
   p.push_frame(&Frame { hdr: f.hdr, codes: &by, flags: f.flags, logic: f.logic }, &mut o); take(&mut o); } } p.flush(&mut o); take(&mut o); out };
 let (x, y) = (run(false), run(true)); let mut s: Vec<f64> = x.iter().zip(&y).filter(|(a, b)| a.1 > f64::MIN && b.1 > f64::MIN).map(|(a, b)| (b.0 - a.0) / (ma / 2.0) * 100.0).collect(); s.sort_by(f64::total_cmp);
 let q = |p: usize| s[(s.len() - 1) * p / 100]; println!("{ma:+} mA in one reading at {us} us: {} changes, drawn of it: lowest {:.0} %, a tenth under {:.0}, half under {:.0}, highest {:.0}", s.len(), q(0), q(10), q(50), q(100)); }
