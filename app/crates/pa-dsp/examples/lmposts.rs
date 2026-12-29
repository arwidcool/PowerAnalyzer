//! What a device saw: the relay to the posts, each change of it with OUT+, and the highest single OUT+ reading while it was closed. lmposts <record>
use pa_dsp::Pairer;
use pa_proto::{Channel, Decoder, SampleState, RLY_CHANGE, RLY_KNOWN, RLY_OUT};
fn main() {
    let d = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let (mut de, mut p, mut o, mut t0, mut was, mut top) = (Decoder::new(), Pairer::default(), vec![], None, None, (0.0f64, 0.0f64));
    let mut over = 0u32;
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let at = p.data_time(&f.hdr);
            p.push_frame(&f, &mut o);
            o.clear();
            let s = (at - *t0.get_or_insert(at)) as f64 / 4e6;
            if f.hdr.relays & RLY_KNOWN == 0 { continue; }
            let shut = f.hdr.relays & RLY_OUT != 0;
            let k0 = if f.hdr.relays & RLY_CHANGE != 0 { (f.hdr.relays & 0x7FF) as usize } else { 0 };
            let v: Vec<(usize, f64)> = (0..f.hdr.count as usize).filter(|&k| Channel::from_flag(f.flags[k]) == Channel::Volt && SampleState::from_flag(f.flags[k]) == SampleState::Valid).map(|k| (k, p.conv.volts(f.code(k)))).collect();
            if was != Some(shut) {
                if top.0 > 0.0 { println!("      highest while closed {:.4} V at {:.4} s, {over} readings over 4.35 V", top.0, top.1); }
                println!("{s:9.4} s relay {} at OUT+ {:.3} V", if shut { "closed" } else { "open" }, v.iter().find(|x| x.0 >= k0).or(v.last()).map_or(f64::NAN, |x| x.1));
                was = Some(shut); top = (0.0, 0.0); over = 0;
            }
            if shut { for x in v.iter().filter(|x| x.0 >= k0) { if x.1 > top.0 { top = (x.1, s); } over += (x.1 > 4.35) as u32; } }
        }
    }
    println!("      highest while closed {:.4} V at {:.4} s, {over} readings over 4.35 V", top.0, top.1);
}
