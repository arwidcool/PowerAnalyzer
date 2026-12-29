//! Every change LOW to MID where MID runs into its lower end: what the normal view draws against the load's level, inside the first 3 us of MID's return, against what is drawn 3 to 10 us behind it, and outside them.
//! vhold <record>..: s, OUT+, LOW uA, us from the change to the return, `late` when the unit sampled LOW on for over 50 us, level, then lowest@us highest@us from the return on, uA; next: 3 (FROM) to 15 us behind it.
use pa_dsp::{pair::pause_before, Pairer, Point};
use pa_proto::{Channel, Decoder, SampleState};
struct Change { t0: u64, back: Option<u64>, volts: f64, low: f64, late: bool, until: u64 }
fn changes(d: &[u8]) -> (Vec<Change>, u64) {
    let (mut de, mut p, mut o, mut volt, mut first, mut v) = (Decoder::new(), Pairer::default(), vec![], 0.0, None, Vec::<Change>::new());
    let (mut h, mut fell, mut was, mut far, mut off, mut came) = ([0.0f64; 8], None::<u64>, Channel::High, 0, 0, 0u64);
    for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
        let mut at = p.data_time(&f.hdr);
        first.get_or_insert(at);
        p.push_frame(&f, &mut o); o.clear();
        for j in 0..f.hdr.count as usize {
            at += pause_before(&f.hdr, f.flags, j);
            let (ch, ok) = (Channel::from_flag(f.flags[j]), SampleState::from_flag(f.flags[j]) == SampleState::Valid);
            match ch {
                Channel::Volt => if ok { volt = p.conv.volts(f.code(j)); },
                Channel::Low | Channel::Mid | Channel::High if ok || ch == was => {
                    if was == Channel::Mid && ch != was { if let Some(c) = v.last_mut() { c.until = c.until.min(at); } }
                    if ch == Channel::Low && ok {
                        if was != ch { h = [0.0; 8]; fell = None; }
                        h.rotate_left(1); h[7] = p.conv.amps(ch, f.code(j), volt).unwrap_or(0.0) * 1e6;
                        if fell.is_none() && h[4] > 150.0 && h[7] < 20.0 { fell = Some(at); }
                    } else if ch == Channel::Mid {
                        if was == Channel::Low {
                            let mut s = h; s.sort_by(f64::total_cmp);
                            v.push(Change { t0: at, back: None, volts: volt, low: s[4], late: fell.is_some_and(|x| at - x > 200 && at - x < 8000), until: u64::MAX });
                            (far, off) = (0, 0);
                        }
                        if f.code(j) < 107 { far = if off >= 3 { 1 } else { far + 1 }; off = 0; } else {
                            if off == 0 { came = at; }
                            off += 1;
                            if let Some(c) = v.last_mut().filter(|c| off == 3 && far >= 16 && (60..2700).contains(&(came - c.t0))) { c.back = Some(came); }
                        }
                    }
                    was = ch;
                }
                _ => {}
            }
            at += 4;
        }
    } }
    v.retain(|c| c.back.is_some());
    (v, first.unwrap_or(0))
}
fn main() {
    let from: u64 = std::env::var("FROM").map_or(12, |x| x.parse::<u64>().unwrap() * 4);
    for n in std::env::args().skip(1) {
        let d = std::fs::read(&n).unwrap();
        let (v, first) = changes(&d);
        let (mut de, mut p, mut o, mut k, mut q) = (Decoder::new(), Pairer::default(), vec![], 0, Vec::<Point>::new());
        let mut take = |o: &mut Vec<Point>, end: bool| {
            q.extend(o.drain(..).filter(|x| v.get(k).is_some_and(|c| (x.t + 100) * 10 > c.t0)));
            while let Some(c) = v.get(k).filter(|c| end || q.last().is_some_and(|x| x.t * 10 > c.t0 + 9000)) {
                let a = c.back.unwrap();
                let near = |x: &&Point| x.ok && x.range == 1 && x.t * 10 + 10 > c.t0 && x.t * 10 < c.until.min(c.t0 + 9000);
                let mut l: Vec<f64> = q.iter().filter(near).filter(|x| x.t * 10 > a + 160).map(|x| x.amps * 1e6).collect();
                l.sort_by(f64::total_cmp);
                if l.len() > 30 {
                    let level = l[l.len() / 2];
                    let mut b: Vec<f64> = q.iter().filter(near).filter(|x| x.t * 10 >= a + 12 && x.t * 10 < a + 42).map(|x| x.amps * 1e6).collect();
                    b.sort_by(f64::total_cmp);
                    let behind = b.get(b.len() / 2).copied().unwrap_or(level);
                    let edge = |x: &Point| x.t * 10 + 14 > a && x.t * 10 < a + 12;
                    let e = |inside: bool| q.iter().filter(near).filter(|x| edge(x) == inside && x.t * 10 < a + 1600).fold((f64::MAX, 0.0, f64::MIN, 0.0), |z, x| {
                        let (y, us) = (x.amps * 1e6 - if inside { behind } else { level }, (x.t as f64 * 10.0 - a as f64) / 4.0);
                        (if y < z.0 { y } else { z.0 }, if y < z.0 { us } else { z.1 }, if y > z.2 { y } else { z.2 }, if y > z.2 { us } else { z.3 })
                    });
                    let (i, x) = (e(true), e(false));
                    // Right behind them: 3 to 15 us, against the same as inside.
                    let n3 = q.iter().filter(near).filter(|x| x.t * 10 >= a + from && x.t * 10 < a + 60).map(|x| x.amps * 1e6 - behind).fold((f64::MAX, f64::MIN), |z, y| (z.0.min(y), z.1.max(y)));
                    println!("{} {:.4} {:.2} {:.0} {:.0} {} {level:.0} in {:.0}@{:.1} {:+.0}@{:.1} out {:.0}@{:.1} {:+.0}@{:.1} next {:.0} {:+.0} of {behind:.0}", &n.rsplit('/').next().unwrap().trim_end_matches(".bin"), (c.t0 - first) as f64 / 4e6, c.volts, c.low, (a - c.t0) as f64 / 4.0, if c.late { "late" } else { "-" }, i.0, i.1, i.2, i.3, x.0, x.1, x.2, x.3, n3.0, n3.1);
                }
                k += 1;
                let next = v.get(k).map_or(u64::MAX, |c| c.t0);
                q.retain(|x| (x.t + 100) * 10 > next);
            }
        };
        for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() { p.push_frame(&f, &mut o); take(&mut o, false); } }
        p.flush(&mut o); take(&mut o, true);
    }
}
