//! Range changes per 10 ms where there are more than <n>: lmflip <file> [n]. And single samples around <s>: lmflip <file> at <s> <count>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], vec![]);
    p.plain = true;
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } }
    let t0 = v[0].t;
    if a.get(2).is_some_and(|x| x == "at") {
        let t = t0 + (a[3].parse::<f64>().unwrap() * 4e5) as u64;
        let k = v.partition_point(|q| q.t < t);
        for q in &v[k..(k + a[4].parse::<usize>().unwrap()).min(v.len())] { println!("{:.6} {} {:.4} V {:9.3} mA{}", (q.t - t0) as f64 / 4e5, ["L", "M", "H"][q.range as usize & 3], q.volts, q.amps * 1e3, if q.ok { "" } else { " x" }); }
        return;
    }
    let lim: u32 = a.get(2).map_or(20, |x| x.parse().unwrap());
    let (mut n, mut b, mut was) = (0u32, 0u64, 9u8);
    for q in &v { let k = (q.t - t0) / 4000; if k != b { if n > lim { println!("{:.2} s: {n} changes in 10 ms", b as f64 / 100.0); } n = 0; b = k; } if q.range != was { n += 1; was = q.range; } }
}
