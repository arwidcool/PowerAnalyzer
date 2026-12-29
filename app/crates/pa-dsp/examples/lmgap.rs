//! Every place where frames are lost, the sampling starts again or the flags change: lmgap <file>
use pa_proto::Decoder;
fn main() {
    let d = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let (mut de, mut t0, mut last) = (Decoder::new(), None, None::<(u32, u32, u32, u16, u32, u32)>);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let h = &f.hdr;
            let z = *t0.get_or_insert(h.t_us);
            let n = (h.seq, h.run, h.lost_total, h.flags, h.acq_drops, h.first);
            if let Some(l) = last {
                if h.seq != l.0.wrapping_add(1) || h.run != l.1 || h.lost_total != l.2 || h.acq_drops != l.4 || (h.flags ^ l.3) & !7 != 0 {
                    println!("{:9.4} s seq {}{} run {}->{} lost {} (+{}) gap {} drops {} (+{}) flags {:04x}->{:04x} first {}", h.t_us.wrapping_sub(z) as f64 / 1e6, h.seq, if h.seq != l.0.wrapping_add(1) { " JUMP" } else { "" }, l.1, h.run, h.lost_total, h.lost_total.wrapping_sub(l.2), h.lost_gap, h.acq_drops, h.acq_drops.wrapping_sub(l.4), l.3, h.flags, h.first);
                }
            }
            last = Some(n);
        }
    }
}
