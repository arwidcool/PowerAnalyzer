//! What is left at the LOW and MID changes, page as built against nothing taken off: lmscore <raw.bin>...
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, F_SLOPE};
fn read(d: &[u8], plain: bool) -> Vec<Point> {
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new());
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(mut f) = de.next_frame() { if plain { f.hdr.flags &= !F_SLOPE; } p.push_frame(&f, &mut o); v.append(&mut o); } }
    p.flush(&mut o); v.append(&mut o); v
}
const W_AT: usize = 5;
fn main() {
    for n in std::env::args().skip(1) {
        let d = std::fs::read(&n).unwrap();
        let (raw, v) = std::thread::scope(|s| { let a = s.spawn(|| read(&d, true)); let b = s.spawn(|| read(&d, false)); (a.join().unwrap(), b.join().unwrap()) });
        println!("== {}", n.rsplit('/').next().unwrap());
        for (what, from, to, a, b) in [("LOW to MID, load", 0u8, 1u8, 80.0, 700.0), ("LOW to MID, none", 0, 1, -20.0, 60.0), ("MID to LOW", 1, 0, -60.0, 700.0)] {
            let mut r: Vec<[f64; 6]> = vec![]; let (mut last, mut worst) = (0, vec![]);
            for k in 400..v.len().saturating_sub(700) {
                if v[k - 1].range != from || v[k].range != to || k < last { continue; }
                last = k + 40;
                let m = |w: &[Point], i: i32, j: i32, f: &dyn Fn(&Point) -> f64| { let x: Vec<f64> = w[(k as i32 + i) as usize..(k as i32 + j) as usize].iter().filter(|q| q.ok).map(f).collect(); if x.is_empty() { f64::NAN } else { x.iter().sum::<f64>() / x.len() as f64 } };
                let ua = |q: &Point| q.amps * 1e6; let u = |q: &Point| q.volts;
                let v0 = m(&v, -26, 0, &u); if v0 < 3.0 || (m(&v, 240, 280, &u) - v0).abs() > 8e-3 || (m(&v, -300, -200, &u) - v0).abs() > 5e-3 { continue; }
                let low = if from == 0 { m(&raw, -6, 0, &ua) } else { m(&raw, -170, -80, &ua) }; if !(low >= a && low < b) { continue; }
                let later = m(&raw, 300, 600, &ua); let base = later.min(low);
                let pk = |w: &[Point], i: i32, j: i32| (i..j).step_by(4).map(|q| m(w, q, q + 4, &ua) - base).filter(|x| x.is_finite()).fold(0f64, |m, x| if x.abs() > m.abs() { x } else { m });
                let e = [pk(&raw, -40, 0), pk(&v, -40, 0), pk(&raw, 0, 48), pk(&v, 0, 48), pk(&raw, 48, 280), pk(&v, 48, 280)];
                r.push(e.map(f64::abs)); worst.push((e[W_AT].abs(), (v[k].t - v[0].t) as f64 / 4e5, v0, low, e[W_AT]));
            }
            if r.is_empty() { continue; }
            let q = |i: usize| { let mut x: Vec<f64> = r.iter().map(|r| r[i]).collect(); x.sort_by(f64::total_cmp); let n = x.len() - 1; format!("{:6.0}{:6.0}{:6.0}", x[n / 2], x[n * 9 / 10], x[n]) };
            println!("{what:17} n{:4} | 0.1 ms before {} -> {} | to 0.12 ms {} -> {} | to 0.7 ms {} -> {}", r.len(), q(0), q(1), q(2), q(3), q(4), q(5));
            worst.sort_by(|a, b| b.0.total_cmp(&a.0)); if std::env::var("W").is_ok() { for w in worst.iter().take(5) { println!("      {:9.4} s {:5.2} V before {:4.0} left {:6.0}", w.1, w.2, w.3, w.4); } }
        }
    }
}
