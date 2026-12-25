//! The changes LOW to MID where a record and the same one in the new order (reorder.rs) differ most, sample by sample, uA.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn read(a: &str) -> Vec<Point> {
    let d = std::fs::read(a).unwrap();
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); } }
    p.flush(&mut o);
    o
}
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (o, n) = (read(&a[1]), read(&a[2]));
    let off = n[0].t as i64 - o[0].t as i64;
    println!("points {} {}, first {off}", o.len(), n.len());
    let mut v = vec![];
    for i in 40..o.len() - 80 {
        if o[i].range == 1 && o[i - 1].range == 0 && (1..9).any(|k| o[i - k].ok && o[i - k].range == 0) {
            let j = (o[i].t as i64 - n[0].t as i64) as usize;
            if j + 80 > n.len() || n[j].t != o[i].t { continue; }
            let w = (0..40).filter(|k| o[i + k].ok && n[j + k].ok).map(|k| (o[i + k].amps - n[j + k].amps).abs()).fold(0.0, f64::max);
            v.push((w, i, j));
        }
    }
    v.sort_by(|a, b| b.0.total_cmp(&a.0));
    println!("changes {}, over 1 mA apart: {}", v.len(), v.iter().filter(|x| x.0 > 1e-3).count());
    for &(w, i, j) in v.iter().take(4) {
        println!("{:.4} s, {:.0} uA apart", o[i].t as f64 / 4e5, w * 1e6);
        for (s, i) in [(&o, i), (&n, j)] { println!("  {}", s[i - 4..i + 28].iter().map(|q| format!("{}{:.0}", ["L", "M", "H"][q.range as usize], q.amps * 1e6) + if q.ok { " " } else { "x " }).collect::<String>()); }
    }
    let (mut top, mut last) = (vec![], 0usize);
    let (mut only_o, mut only_n) = (0, 0);
    for i in 0..o.len().min(n.len()) {
        only_o += (o[i].ok && !n[i].ok) as u32; only_n += (!o[i].ok && n[i].ok) as u32;
        if o[i].ok && n[i].ok { let w = (o[i].amps - n[i].amps).abs(); if w > 1e-3 { top.push((w, i)); } }
        else if n[i].ok && n[i].amps.abs() > 3e-3 && i > last + 100 { last = i; if only_n < 400 { println!("only new {:.4} s {:.0} uA", n[i].t as f64 / 4e5, n[i].amps * 1e6); } }
    }
    println!("value only old {only_o}, only new {only_n}, over 1 mA apart {}", top.len());
    top.sort_by(|a, b| b.0.total_cmp(&a.0));
    for &(w, i) in top.iter().take(5) {
        println!("{:.5} s, {:.0} uA apart", o[i].t as f64 / 4e5, w * 1e6);
        for s in [&o, &n] { println!("  {}", s[i - 8..i + 16].iter().map(|q| format!("{}{:.0}@{:.4}", ["L", "M", "H"][q.range as usize], q.amps * 1e6, q.volts) + if q.ok { " " } else { "x " }).collect::<String>()); }
    }
}
