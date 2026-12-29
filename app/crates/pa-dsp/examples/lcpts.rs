//! Every point of a stretch, as measured and as shown, for a picture. lcpts <record> <from s> <to s> <out.bin>: t s, uA measured, V, range, ok, uA shown; f64 each.
//! lcpts <record> list <step s>: highest and lowest single point of the measured current and OUT+, by stretch.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
use std::io::Write;
fn read(d: &[u8], plain: bool) -> Vec<Point> {
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::new());
    p.plain = plain;
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } }
    p.flush(&mut o); v.append(&mut o); v
}
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let v = read(&d, true);
    let t0 = v[0].t;
    if a[2] == "list" {
        let n = (a[3].parse::<f64>().unwrap() * 4e5) as usize;
        for w in v.chunks(n) {
            let e = |f: &dyn Fn(&Point) -> f64| w.iter().filter(|p| p.ok).map(f).fold((f64::MAX, f64::MIN), |q, x| (q.0.min(x), q.1.max(x)));
            let (i, u) = (e(&|p| p.amps * 1e6), e(&|p| p.volts * 1e3));
            println!("{:8.4} r{}{} I {:9.1} {:9.1} uA  V {:7.1} {:7.1} mV", (w[0].t - t0) as f64 / 4e5, w[0].range, w[w.len() - 1].range, i.0, i.1, u.0, u.1);
        }
        return;
    }
    let s = read(&d, false);
    let (x, y): (f64, f64) = (a[2].parse().unwrap(), a[3].parse().unwrap());
    let mut w = std::io::BufWriter::new(std::fs::File::create(&a[4]).unwrap());
    for (p, q) in v.iter().zip(&s) {
        let t = (p.t - t0) as f64 / 4e5;
        if t >= x && t < y { for z in [t, p.amps * 1e6, p.volts, p.range as f64, p.ok as u8 as f64, q.amps * 1e6] { w.write_all(&z.to_le_bytes()).unwrap(); } }
    }
}
