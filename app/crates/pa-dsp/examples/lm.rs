//! Every change LOW to MID after a steady LOW, no load: rms and peak of the first 60 us and 1 ms, uA, and values missing. lm <raw.bin>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let d = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); } }
    p.flush(&mut o);
    let (mut a, mut b, mut last) = (vec![], vec![], 0);
    for i in 400..o.len() - 400 {
        if o[i].range == 1 && o[i - 1].range == 0 && i > last + 400 {
            last = i;
            let g = |n: usize| { let v: Vec<f64> = o[i..i + n].iter().filter(|q| q.ok).map(|q| q.amps * 1e6).collect(); ((v.iter().map(|x| x * x).sum::<f64>() / v.len().max(1) as f64).sqrt(), v.iter().fold(0.0, |m: f64, x| m.max(x.abs())), n - v.len()) };
            let (x, y) = (g(24), g(400));
            println!("{:8.4} s {:6.3} V  60 us: rms {:6.0} peak {:6.0} missing {:2} | 1 ms: rms {:6.0} peak {:6.0} missing {:3}", o[i].t as f64 / 4e5, o[i].volts, x.0, x.1, x.2, y.0, y.1, y.2);
            a.push(x.1); b.push(y.1);
        }
    }
    for v in [&mut a, &mut b] { v.sort_by(f64::total_cmp); }
    println!("{} changes; peak median / worst: 60 us {:.0} / {:.0}, 1 ms {:.0} / {:.0} uA", a.len(), a[a.len() / 2], a[a.len() - 1], b[b.len() / 2], b[b.len() - 1]);
}
