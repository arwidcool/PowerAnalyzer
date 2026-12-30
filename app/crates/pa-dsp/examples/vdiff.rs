//! Where two builds differ: `vdiff write <record> <out>` keeps every point's current of the normal view; `vdiff show <record> <a> <b>` lists the stretches
//! that differ, with their place against the last mark of the unit (its move_at) and the largest difference, and the first single points.
use pa_dsp::Pairer;
use pa_proto::{Decoder, MOVE_OFF};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[2]).unwrap();
    let (mut de, mut p, mut o, mut out, mut marks, mut t0) = (Decoder::new(), Pairer::default(), vec![], vec![], vec![], None);
    let write = a[1] == "write";
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
        let t = p.data_time(&f.hdr) / 10; t0.get_or_insert(t);
        if f.hdr.move_at != 0 { marks.push((t, f.hdr.move_at & MOVE_OFF != 0)); }
        if write { p.push_frame(&f, &mut o); for q in o.drain(..) { out.extend_from_slice(&q.t.to_le_bytes()); out.extend_from_slice(&q.amps.to_le_bytes()); out.extend_from_slice(&(q.range as u64 | (q.ok as u64) << 8).to_le_bytes()); } } else { p.skip_frame(&f); }
    } }
    if write { std::fs::write(&a[3], out).unwrap(); return; }
    let (x, y) = (std::fs::read(&a[3]).unwrap(), std::fs::read(&a[4]).unwrap());
    let g = |v: &[u8], k: usize| { let w = &v[k * 24..k * 24 + 24]; (u64::from_le_bytes(w[..8].try_into().unwrap()), f64::from_le_bytes(w[8..16].try_into().unwrap()), u64::from_le_bytes(w[16..].try_into().unwrap())) };
    let n = (x.len() / 24).min(y.len() / 24); let mut run: Option<(u64, u64, u32, f64)> = None; let t0 = t0.unwrap();
    let say = |r: (u64, u64, u32, f64)| { let m = marks.iter().rev().find(|m| m.0 <= r.0 + 3000).copied().unwrap_or((0, false)); println!("{:.4} s, {} points over {:.2} ms, {:+.2} ms from the frame of a {}, largest {:.2} uA", (r.0 - t0) as f64 / 4e5, r.2, (r.1 - r.0) as f64 / 400.0, (r.0 as f64 - m.0 as f64) / 400.0, if m.1 { "switch-off" } else { "step" }, r.3); };
    for k in 0..n { let (p, q) = (g(&x, k), g(&y, k)); if p.1.to_bits() != q.1.to_bits() { let e = (p.1 - q.1).abs() * 1e6; match &mut run { Some(r) if p.0 < r.1 + 400 => { r.1 = p.0; r.2 += 1; r.3 = r.3.max(e); } _ => { if let Some(r) = run.replace((p.0, p.0, 1, e)) { say(r); } } } } }
    if let Some(r) = run { say(r); }
}
