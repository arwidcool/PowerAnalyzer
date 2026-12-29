//! Every raw sample, valid or not: rawall <record> <mark at s, as in vsteps> <from ms> <to ms>. ms behind the mark, us since the sample before, channel, state, code, uA.
#[path = "vsteps.rs"] #[allow(dead_code)] mod vs;
use pa_dsp::{pair::pause_before, Pairer};
use pa_proto::{Channel, Decoder, SampleState};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let g = |i: usize| a[i].parse::<f64>().unwrap();
    let d = std::fs::read(&a[1]).unwrap();
    let (m, t0) = vs::marks(&d);
    let k = m.iter().min_by(|x, y| ((x.0 - t0) as f64 / 4e5 - g(2)).abs().total_cmp(&((y.0 - t0) as f64 / 4e5 - g(2)).abs())).unwrap().0 * 10;
    let (mut de, mut p, mut o, mut volt, mut last, mut run) = (Decoder::new(), Pairer::default(), vec![], 0.0, 0u64, String::new());
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
        let mut at = p.data_time(&f.hdr);
        p.push_frame(&f, &mut o); o.clear();
        let mut head = false;
        for j in 0..f.hdr.count as usize {
            at += pause_before(&f.hdr, f.flags, j);
            let (ch, st) = (Channel::from_flag(f.flags[j]), SampleState::from_flag(f.flags[j]));
            if ch == Channel::Volt && st == SampleState::Valid { volt = p.conv.volts(f.code(j)); }
            let ms = (at as f64 - k as f64) / 4000.0;
            if ms >= g(3) && ms <= g(4) {
                if !head { head = true; println!("-- frame {:?}", f.hdr); }
                let now = format!("{ch:?} {st:?}");
                let ua = p.conv.amps(ch, f.code(j), volt).map_or(f64::NAN, |x| x * 1e6);
                if ch == Channel::Volt { print!(" v{:.4}", volt); } else { println!("\n{ms:.4} +{:.2} {now}{} {} {ua:.0}", (at - last) as f64 / 4.0, if now == run { "" } else { " *" }, f.code(j)); run = now; }
            }
            last = at;
            at += 4;
        }
    } }
}
