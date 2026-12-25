//! Points over a limit, with the points around the first: big <raw.bin> <mA>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let b = std::fs::read(&a[1]).unwrap();
    let lim: f64 = a[2].parse::<f64>().unwrap() / 1e3;
    let (mut d, mut p, mut o) = (Decoder::new(), Pairer::default(), Vec::new());
    d.feed(&b);
    while let Some(f) = d.next_frame() { p.push_frame(&f, &mut o); }
    p.flush(&mut o);
    let q: Vec<usize> = (0..o.len()).filter(|&i| o[i].ok && o[i].amps.abs() > lim).collect();
    println!("{} points, {} over {} mA", o.len(), q.len(), a[2]);
    if let Some(&i) = q.first() {
        println!("first at point {} last at {}", i, q[q.len() - 1]);
        for j in i.saturating_sub(24)..(q[q.len() - 1].min(i + 120) + 24).min(o.len()) {
            println!("{:5} t {} {:9.5} V {:10.4} mA r{} ok{} skip{}", j as i64 - i as i64, o[j].t, o[j].volts, o[j].amps * 1e3, o[j].range, o[j].ok as u8, o[j].skip as u8);
        }
    }
}
