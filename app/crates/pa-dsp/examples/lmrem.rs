//! Remote sense: every shown OUT+ reading, lowest and highest per ms, the current, and what the unit adds to the volts (less the
//! wires). lmrem <out.tsv> <file>.. in the order of the record. Columns: ms, V low, V high, mA low, mA high, add mV, relay.
use pa_dsp::Pairer;
use pa_proto::{Decoder, RLY_KNOWN, RLY_OUT};
use std::io::Write;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let mut w = std::io::BufWriter::new(std::fs::File::create_new(&a[1]).unwrap());
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    let (mut add, mut on, mut t0, mut ms) = (0.0f64, 0u8, None, 0u64);
    let mut b = [1e9f64, -1e9, 1e9, -1e9];
    for f in &a[2..] {
        let d = std::fs::read(f).unwrap();
        for c in d.chunks(1 << 20) {
            de.feed(c);
            while let Some(f) = de.next_frame() {
                if f.hdr.seq & 1 == 1 { add = f.hdr.g24 as f64 / 1e3; }
                if f.hdr.relays & RLY_KNOWN != 0 { on = (f.hdr.relays & RLY_OUT != 0) as u8; }
                p.push_frame(&f, &mut o);
                for q in o.drain(..) {
                    let z = *t0.get_or_insert(q.t);
                    let k = (q.t - z) / 400;
                    if k != ms {
                        if b[1] > -1e8 { writeln!(w, "{ms}\t{:.6}\t{:.6}\t{:.4}\t{:.4}\t{add:.3}\t{on}", b[0], b[1], b[2] * 1e3, b[3] * 1e3).unwrap(); }
                        b = [1e9, -1e9, 1e9, -1e9];
                        ms = k;
                    }
                    if q.ok || q.v_only { b[0] = b[0].min(q.volts); b[1] = b[1].max(q.volts); }
                    if q.ok { b[2] = b[2].min(q.amps); b[3] = b[3].max(q.amps); }
                }
            }
        }
    }
}
