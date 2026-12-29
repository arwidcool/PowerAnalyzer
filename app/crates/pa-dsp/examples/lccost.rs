//! cost.rs with the load alone as well: lccost <raw.bin> [MB] [from MB]
use pa_dsp::{integrate::Integrator, reduce::{AvgMode, Reducer}, stats::Stats, Pairer, Point};
use pa_proto::Decoder;
use std::time::Instant;

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let mut d = std::fs::read(&a[1]).unwrap();
    let from = a.get(3).map_or(0, |s| s.parse::<usize>().unwrap()) << 20; d.drain(..from); d.truncate(a.get(2).map_or(45, |s| s.parse::<usize>().unwrap()) << 20);
    let best = |f: &mut dyn FnMut()| (0..5).map(|_| { let t = Instant::now(); f(); t.elapsed().as_secs_f64() }).fold(f64::MAX, f64::min);
    let mut pts: Vec<Vec<Point>> = vec![];
    let dec = best(&mut || { let mut de = Decoder::new(); let mut n = 0u64; for c in d.chunks(6232) { de.feed(c); while let Some(f) = de.next_frame() { n += f.hdr.count as u64; } } assert!(n > 0); });
    let both = best(&mut || { let (mut de, mut p) = (Decoder::new(), Pairer::default()); p.alone(std::env::var("ALONE").ok().map(|_| 0.0)); pts.clear(); for c in d.chunks(6232) { de.feed(c); while let Some(f) = de.next_frame() { let mut o = Vec::with_capacity(1100); p.push_frame(&f, &mut o); pts.push(o); } } });
    let sec = pts.iter().map(Vec::len).sum::<usize>() as f64 / 4e5;
    let st = best(&mut || { let (mut x, mut y, mut z) = (Stats::default(), Stats::default(), Stats::default()); for p in pts.iter().flatten().filter(|p| !p.skip) { x.push(p.amps, p.ok); y.push(p.volts, p.ok); z.push(p.amps * p.volts, p.ok); } std::hint::black_box((&x, &y, &z)); });
    let it = best(&mut || { let mut i = Integrator::default(); for p in pts.iter().flatten() { i.push(p); } std::hint::black_box(&i); });
    let re = best(&mut || { let (mut r, mut o) = (Reducer::new(10_000, AvgMode::Mean), vec![]); for p in pts.iter().flatten() { r.push(p, &mut o); } std::hint::black_box(&o); });
    let pc = |t: f64| t / sec * 100.0;
    println!("{:.1} s of stream, % of one core: decode {:.2}, pair and capacitor {:.2}, statistics {:.2}, charge {:.2}, rows {:.2}; all {:.2}", sec, pc(dec), pc(both - dec), pc(st), pc(it), pc(re), pc(both + st + it + re));
}
