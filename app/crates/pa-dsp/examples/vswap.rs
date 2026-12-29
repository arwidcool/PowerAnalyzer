//! Every change LOW to MID within 40 ms behind a step of the set voltage: single readings of MID as measured, by the us since its first one, and points of the
//! normal view. vswap <record> <from us> <to us> [from s] [to s]: a line a change: s, ms behind the mark, V, LOW uA just before, then us:uA. VIEW=1: the normal view by point.
#[path = "vsteps.rs"] #[allow(dead_code)] mod vs;
use pa_dsp::{pair::pause_before, Pairer};
use pa_proto::{Channel, Decoder, SampleState};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let g = |i: usize, d: f64| a.get(i).map_or(d, |x| x.parse::<f64>().unwrap());
    let d = std::fs::read(&a[1]).unwrap();
    let (m, t0) = vs::marks(&d);
    let now = if std::env::var("VIEW").is_ok() { vs::read(&d, 1, &m) } else { vec![] };
    let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
    // LOW: newest readings; MID: since when.
    let (mut low, mut mid, mut volt, mut line): (Vec<f64>, Option<u64>, f64, String) = (vec![], None, 0.0, String::new());
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
        let mut at = p.data_time(&f.hdr);
        p.push_frame(&f, &mut o); o.clear();
        for k in 0..f.hdr.count as usize {
            at += pause_before(&f.hdr, f.flags, k);
            let ok = SampleState::from_flag(f.flags[k]) == SampleState::Valid;
            match Channel::from_flag(f.flags[k]) {
                Channel::Volt if ok => volt = p.conv.volts(f.code(k)),
                Channel::Low if ok => { if let Some(_t) = mid.take() { if !line.is_empty() { println!("{line}"); line.clear(); } } low.push(p.conv.amps(Channel::Low, f.code(k), volt).unwrap_or(0.0) * 1e6); if low.len() > 8 { low.remove(0); } }
                Channel::Mid if ok => {
                    if mid.is_none() {
                        mid = Some(at);
                        let i = m.partition_point(|x| x.0 * 10 <= at);
                        let s = (at / 10 - t0) as f64 / 4e5;
                        if i > 0 && !m[i - 1].1 && at < m[i - 1].0 * 10 + 160_000 && low.len() == 8 && s >= g(4, 0.0) && s < g(5, 1e9) {
                            line = format!("{s:.4} {:.2} {volt:.3} {:.1} {:.1}", (at as f64 / 10.0 - m[i - 1].0 as f64) / 400.0, low[6], low[7]);
                            if !now.is_empty() { let q = now.partition_point(|x| x.t < at / 10); for x in now[q..].iter().take_while(|x| ((x.t - at / 10) as f64) < g(3, 100.0) / 2.5) { line += &format!(" {:.0}:{:.0}", (x.t - at / 10) as f64 * 2.5, x.amps * 1e6); } }
                        }
                        low.clear();
                    }
                    let us = (at - mid.unwrap()) as f64 / 4.0;
                    if !line.is_empty() && now.is_empty() && us >= g(2, 0.0) && us <= g(3, 100.0) { line += &format!(" {us:.0}:{:.0}", p.conv.amps(Channel::Mid, f.code(k), volt).unwrap_or(0.0) * 1e6); }
                }
                Channel::High => { if !line.is_empty() { println!("{line} H"); line.clear(); } mid = None; low.clear(); }
                _ => {}
            }
            at += 4;
        }
    } }
}
