//! Every change LOW to MID or HIGH: s, OUT+, ms since the last mark of the set voltage, the last 6 LOW readings before it, uA, raw. ups <record> [only those over so many ms behind a mark]
#[path = "vsteps.rs"] #[allow(dead_code)] mod vs;
use pa_dsp::{pair::pause_before, Pairer};
use pa_proto::{Channel, Decoder, SampleState};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let over = a.get(2).map_or(0.0, |x| x.parse::<f64>().unwrap());
    let (m, t0) = vs::marks(&d);
    let (mut de, mut p, mut o, mut volt, mut h, mut was, mut n) = (Decoder::new(), Pairer::default(), vec![], 0.0, vec![], Channel::High, 0);
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
        let mut at = p.data_time(&f.hdr);
        p.push_frame(&f, &mut o); o.clear();
        for j in 0..f.hdr.count as usize {
            at += pause_before(&f.hdr, f.flags, j);
            let (ch, st) = (Channel::from_flag(f.flags[j]), SampleState::from_flag(f.flags[j]));
            match ch {
                Channel::Volt => if st == SampleState::Valid { volt = p.conv.volts(f.code(j)); },
                Channel::Low => { was = ch; h.push(format!("{}{:.0}", if st == SampleState::Valid { "" } else { "b" }, p.conv.amps(ch, f.code(j), volt).unwrap_or(0.0) * 1e6)); if h.len() > 10 { h.remove(0); } }
                Channel::Mid | Channel::High => {
                    if was == Channel::Low { n += 1; let i = m.partition_point(|x| x.0 * 10 <= at); let ms = if i > 0 { (at as f64 / 10.0 - m[i - 1].0 as f64) / 400.0 } else { -1.0 };
                        if ms > over && f.hdr.output_on() { println!("{:.4} s {volt:.4} V {ms:.2} ms behind a mark {ch:?}: {}", (at / 10 - t0) as f64 / 4e5, h.join(" ")); } }
                    was = ch; h.clear();
                }
                _ => {}
            }
            at += 4;
        }
    } }
    println!("changes {n}");
}
