//! The marks and flags of a record: vmarks <record>..: sample rate, C, frames, every mark with its time, and the stretches of F_MOVE.
use pa_dsp::Pairer;
use pa_proto::{Decoder, F_MOVE, F_SLOPE};
fn main() {
    for n in std::env::args().skip(1) {
        let d = std::fs::read(&n).unwrap();
        let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
        let (mut frames, mut on, mut t0, mut out, mut sps, mut slope) = (0, false, None, String::new(), 0, 0);
        for c in d.chunks(1 << 20) {
            de.feed(c);
            while let Some(f) = de.next_frame() {
                let t = p.data_time(&f.hdr);
                let s = (t - *t0.get_or_insert(t)) as f64 / 4e6;
                frames += 1;
                sps = f.hdr.sps;
                slope += (f.hdr.flags & F_SLOPE != 0) as u32;
                if f.hdr.move_at != 0 { out += &format!(" mark {s:.4}+{}", f.hdr.move_at); }
                let m = f.hdr.flags & F_MOVE != 0;
                if m != on { out += &format!(" {}{s:.4}", if m { "[" } else { "]" }); on = m; }
                p.push_frame(&f, &mut o);
                o.clear();
            }
        }
        println!("{} sps {sps} C {:.2} uF slope {slope} of {frames}:{out}", n.rsplit('/').next().unwrap(), p.conv.cal.cap_f * 1e6);
    }
}
