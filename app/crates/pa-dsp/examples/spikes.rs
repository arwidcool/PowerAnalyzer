//! A steady record through the page's reader: every point more than LIMIT uA from the median, in groups. spikes <raw.bin> [uA]
//! Exit code 1 when there is one.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let lim: f64 = a.get(2).map_or(10.0, |x| x.parse().unwrap());
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o, mut frames) = (Decoder::new(), Pairer::default(), Vec::<Point>::new(), 0);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            if frames == 0 { println!("{:?}", f.hdr); }
            frames += 1;
            p.push_frame(&f, &mut o);
        }
    }
    p.flush(&mut o);
    // The first 10 ms have no voltage before them, so their lines are short: given apart.
    let start: Vec<f64> = o.drain(..4000.min(o.len() / 2)).filter(|q| q.ok).map(|q| q.amps * 1e6).collect();
    let mut v: Vec<f64> = o.iter().filter(|q| q.ok).map(|q| q.amps * 1e6).collect();
    v.sort_by(f64::total_cmp);
    let m = v[v.len() / 2];
    println!("first 10 ms: furthest {:.2} uA", start.iter().map(|x| (x - m).abs()).fold(0.0, f64::max));
    let (mut n, mut groups, mut last) = (0, 0, 0u64);
    for q in o.iter().filter(|q| q.ok && (q.amps * 1e6 - m).abs() > lim) {
        n += 1;
        if groups == 0 || q.t > last + 40 {
            groups += 1;
            if groups <= 40 { println!("{:10.6} s range {} {:8.1} uA {:.4} V", q.t as f64 / 4e5, q.range, q.amps * 1e6 - m, q.volts); }
        }
        last = q.t;
    }
    println!("{frames} frames, {} points, {} without a value, median {m:.2} uA, low {:.2}, high {:.2}, over {lim} uA: {n} in {groups} groups", o.len(), o.iter().filter(|q| !q.ok).count(), v[0] - m, v[v.len() - 1] - m);
    std::process::exit((n > 0) as i32);
}
