//! Every LOW to MID change: where MID reads again behind its end, its readings there as measured and as shown, uA, 2.5 us apart, `|` for one MID could not read: lmsee <record> <s> [<s>..]
use pa_dsp::{pair::Cause, Pairer, Point};
use pa_proto::Decoder;
fn read(d: &[u8], plain: bool) -> Vec<Point> { let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new()); p.plain = plain; for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } } p.flush(&mut o); v.append(&mut o); v }
fn main() { let a: Vec<String> = std::env::args().collect(); let d = std::fs::read(&a[1]).unwrap(); let (v, w) = std::thread::scope(|s| { let h = s.spawn(|| read(&d, true)); let w = read(&d, false); (h.join().unwrap(), w) });
    let mut rows = vec![];
    for k in 400..v.len().saturating_sub(700) { if v[k - 1].range == 0 && v[k].range == 1 && v[k..k + 400].iter().all(|p| p.range == 1) && v[k - 40..k].iter().all(|p| p.range == 0) {
        let u = |i: usize| v[i].amps * 1e6; let low = u(k - 3);
        // The biggest rise from one sample to the next, 60 to 900 us behind the change.
        let j = (k + 24..k + 360).max_by(|&i, &j| (u(i) - u(i - 1)).total_cmp(&(u(j) - u(j - 1)))).unwrap(); if u(j) - u(j - 1) < 500.0 { rows.push((low, format!("{:9.5} s LOW {low:4.0}  no kick over 500 uA in one sample", v[k].t as f64 * 2.5e-6))); continue; }
        let l = |x: &Vec<Point>, r: std::ops::Range<usize>| x[r].iter().map(|p| format!("{:5.0}", p.amps * 1e6)).collect::<String>();
        rows.push((low, format!("{:9.5} s LOW {low:4.0}  reads again {:5.1} us  measured{}  shown{}  shown 40 us on{}", v[k].t as f64 * 2.5e-6, (j - k) as f64 * 2.5, l(&v, j..j + 6), l(&w, j - 1..j + 6), l(&w, j + 16..j + 20)))); } }
    rows.sort_by(|a, b| a.0.total_cmp(&b.0)); for r in &rows { println!("{}", r.1); } println!("{} changes", rows.len()); }
