//! Every point of a stretch as shown now and with the load alone. lcone <record> <from s> <to s> <out>: t ms, uA now, uA load, V, range; f64. `sum`: only the largest single points.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
pub fn read(d: &[u8], alone: Option<f64>) -> Vec<Point> {
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::new());
    p.alone(alone);
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); v.append(&mut o); } }
    p.flush(&mut o); v.append(&mut o); v
}
pub fn both(d: &[u8]) -> (Vec<Point>, Vec<Point>) { std::thread::scope(|s| { let h = s.spawn(|| read(d, Some(0.0))); let a = read(d, None); (a, h.join().unwrap()) }) }
fn main() {
    let a: Vec<String> = std::env::args().collect(); let d = std::fs::read(&a[1]).unwrap(); let (v, w) = both(&d); assert_eq!(v.len(), w.len());
    let (x, y): (f64, f64) = (a[2].parse().unwrap(), a[3].parse().unwrap()); let t0 = v[0].t; let mut o = vec![];
    for (p, q) in v.iter().zip(&w) { let t = (p.t - t0) as f64 / 4e5; if t >= x && t < y { for z in [t * 1e3, p.amps * 1e6, q.amps * 1e6, p.volts, p.range as f64] { o.extend_from_slice(&z.to_le_bytes()); } } }
    std::fs::write(&a[4], o).unwrap();
}
