//! Every 0.1 s of a whole raw record as the app shows it: same decoder, pairing and subtraction, plain mean of every sample with a value.
//!   tenth <raw.bin> [samples in a window, 40000]  ->  end of the window s, OUT+ V, nA, samples with a value, range at the end
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
use std::io::{BufWriter, Read, Write};

fn main() {
    let window: usize = std::env::args().nth(2).map_or(40_000, |s| s.parse().unwrap());
    let mut f = std::fs::File::open(std::env::args().nth(1).unwrap()).unwrap();
    let mut o = BufWriter::new(std::io::stdout());
    let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::<Point>::new());
    let (mut b, mut n) = (vec![0u8; 4 << 20], 0usize);
    loop {
        let k = f.read(&mut b).unwrap();
        d.feed(&b[..k]);
        while let Some(fr) = d.next_frame() {
            p.push_frame(&fr, &mut out);
        }
        if k == 0 {
            p.flush(&mut out);
        }
        let whole = out.len() / window * window;
        for w in out[..whole].chunks(window) {
            n += 1;
            let (mut a, mut v, mut c) = (0.0, 0.0, 0usize);
            for q in w.iter().filter(|q| q.ok) {
                a += q.amps as f64;
                v += q.volts as f64;
                c += 1;
            }
            let m = c.max(1) as f64;
            writeln!(o, "{:.4},{:.5},{:.2},{},{}", (n * window) as f64 / 4e5, v / m, a / m * 1e9, c, w[window - 1].range).unwrap();
        }
        out.drain(..whole);
        if k == 0 {
            break;
        }
    }
}
