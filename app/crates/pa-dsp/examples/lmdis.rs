//! Every change of the output and the discharge relay, OUT+ as measured and as shown just before, at and behind it. lmdis <record>
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, RLY_CHANGE, RLY_DIS, RLY_KNOWN, RLY_OUT};
fn read(d: &[u8], plain: bool) -> (Vec<Point>, Vec<(u64, bool, bool)>) {
    let (mut de, mut p, mut o, mut v, mut r, mut was) = (Decoder::new(), Pairer::default(), vec![], Vec::<Point>::new(), vec![], None);
    p.plain = plain;
    p.see_all = plain;
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let at = p.data_time(&f.hdr);
            if f.hdr.relays & RLY_KNOWN != 0 {
                let now = (f.hdr.relays & RLY_OUT != 0, f.hdr.relays & RLY_DIS != 0);
                if was.replace(now) != Some(now) { r.push((at + if f.hdr.relays & RLY_CHANGE != 0 { (f.hdr.relays & 0x7FF) as u64 * 4 } else { 0 }, now.0, now.1)); }
            }
            p.push_frame(&f, &mut o);
            v.append(&mut o);
        }
    }
    p.flush(&mut o);
    v.append(&mut o);
    (v, r)
}
fn main() {
    let d = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let ((m, r), (s, _)) = std::thread::scope(|t| { let h = t.spawn(|| read(&d, true)); let s = read(&d, false); (h.join().unwrap(), s) });
    let t0 = s[0].t;
    let near = |v: &[Point], t: u64| { let k = v.partition_point(|p| p.t < t).min(v.len() - 1); v[k].volts };
    for (at, out, dis) in r {
        let t = at / 10;
        println!("{:9.4} s output relay {} discharge relay {}", (t.saturating_sub(t0)) as f64 * 2.5e-6, if out { "closed" } else { "open  " }, if dis { "closed" } else { "open  " });
        for (n, v) in [("measured", &m), ("shown", &s)] { println!("      {n:8} {}", [-4000i64, -400, -40, 0, 40, 400, 4000, 40000, 200000].iter().map(|x| format!("{:+.1} ms {:.3} V | ", *x as f64 * 2.5e-3, near(v, (t as i64 + x).max(t0 as i64) as u64))).collect::<String>()); }
    }
}
