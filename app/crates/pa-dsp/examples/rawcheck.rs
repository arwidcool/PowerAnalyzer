//! What the engine makes of a raw stream record: `cargo run --release -p pa-dsp --example rawcheck -- <file>`.
use pa_dsp::Pairer;
use pa_proto::Decoder;

fn main() {
    let b = std::fs::read(std::env::args().nth(1).expect("file")).expect("read");
    let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
    let (mut n, mut ok, mut skip, mut gap, mut slip, mut next) = (0u64, 0u64, 0u64, 0u64, 0u64, None);
    let (mut vmin, mut low) = (f64::MAX, Vec::new());
    for c in b.chunks(1 << 16) {
        d.feed(c);
        while let Some(f) = d.next_frame() {
            out.clear();
            p.push_frame(&f, &mut out);
            for q in &out {
                n += 1;
                slip += next.is_some_and(|x| x != q.t) as u64;
                next = Some(q.t + 1);
                if q.ok {
                    ok += 1;
                    vmin = vmin.min(q.volts);
                    if q.volts < 0.065 {
                        low.push(q.t as f64 / 400e3);
                    }
                } else if q.skip {
                    skip += 1;
                } else {
                    gap += 1;
                }
            }
        }
    }
    println!("points {n}, valid {ok}, not measured {skip}, gaps {gap}, time slips {slip}");
    println!("lowest voltage {vmin:.6} V, points under 65 mV {}: at {low:.3?} s", low.len());
}
