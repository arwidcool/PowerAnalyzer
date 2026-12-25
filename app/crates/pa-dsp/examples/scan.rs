//! scan <capture.bin>: decode a raw stream capture, print the loss counters and a summary.
//! Same counters as firmware/main-h417/tools/pa_stream.py and tools/raw/rawdec.rs.
use pa_dsp::{Integrator, Pairer, Stats};
use pa_proto::Decoder;
use std::io::Read;

fn main() {
    let path = std::env::args().nth(1).expect("scan <capture.bin>");
    let mut f = std::fs::File::open(&path).expect("open");
    let (mut d, mut p) = (Decoder::new(), Pairer::default());
    let (mut pts, mut st, mut it) = (Vec::new(), Stats::default(), Integrator::default());
    let mut buf = vec![0u8; 1 << 20];
    loop {
        let n = f.read(&mut buf).expect("read");
        if n == 0 { break; }
        d.feed(&buf[..n]);
        while let Some(fr) = d.next_frame() {
            pts.clear();
            p.push_frame(&fr, &mut pts);
            for q in &pts { st.push(q.amps, q.ok); it.push(q); }
        }
    }
    let c = d.counters;
    println!("frames {} idle {} resync {} seqgap {} lost {} valid {} drop {} blank {} bad {}",
        c.frames, c.idle, c.resync, c.seq_gap, c.lost, c.valid, c.drop, c.blank, c.bad);
    println!("points {} gaps {} mean {:.3e} A min {:.3e} max {:.3e} sd {:.3e} charge {:.4e} C energy {:.4e} J (uncorrected)",
        st.n, st.gaps, st.mean(), st.min, st.max, st.sd(), it.coulombs(), it.joules());
}
