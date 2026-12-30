//! The relays in the first seconds, with OUT+ at each change: lmrelay <record> <seconds>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let end: f64 = a[2].parse().unwrap();
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    let (mut t0, mut was) = (None, None);
    'all: for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let at = p.data_time(&f.hdr);
            p.push_frame(&f, &mut o);
            o.clear();
            let s = (at - *t0.get_or_insert(at)) as f64 / 4e6;
            if s > end { break 'all; }
            let conv = p.conv;
            let v: Vec<f64> = (0..f.hdr.count as usize).filter(|&k| pa_proto::Channel::from_flag(f.flags[k]) == pa_proto::Channel::Volt).map(|k| conv.volts(f.code(k)) as f64).collect();
            let now = (f.hdr.relays, f.hdr.flags);
            if was != Some(now) { was = Some(now); println!("{s:8.4} s relays {:#06x} flags {:#06x} OUT+ {:.3} to {:.3} V", now.0, now.1, v.first().unwrap_or(&f64::NAN), v.last().unwrap_or(&f64::NAN)); }
        }
    }
}
