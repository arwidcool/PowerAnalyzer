//! Every marked step of the set voltage in each record: highest and lowest SINGLE point by range, with the ms from the unit's mark, as measured, in the
//! normal view and with the load alone. With nothing connected all of it is error. OUT+ too: its lowest and highest single reading.
//! vsteps <record>.. (or - for a list on stdin). VS_TWO=1: without the load alone, it takes long. VS_FREE=1: only steps with nothing drawn before and behind. VS_MV=a,b: only sizes a to b mV.
use pa_dsp::{Pairer, Point};
use pa_proto::{Decoder, MOVE_OFF};
use std::io::{BufRead, Write};
use std::sync::{atomic::{AtomicUsize, Ordering}, Mutex};

/// The marks of a record: point, switch-off. And the first point.
pub fn marks(d: &[u8]) -> (Vec<(u64, bool)>, u64) {
    let (mut de, mut p, mut m, mut t0) = (Decoder::new(), Pairer::default(), vec![], None);
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            let at = p.data_time(&f.hdr);
            t0.get_or_insert(at / 10);
            if f.hdr.move_at != 0 && f.hdr.count > 0 {
                let k = ((f.hdr.move_at & !MOVE_OFF) as usize).clamp(1, f.hdr.count as usize) - 1;
                let ran: u64 = (0..=k).map(|k| pa_dsp::pair::pause_before(&f.hdr, f.flags, k)).sum();
                m.push(((at + k as u64 * pa_dsp::pair::Slot::of(&f.hdr).0 + ran) / 10, f.hdr.move_at & MOVE_OFF != 0));
            }
            p.skip_frame(&f);
        }
    }
    (m, t0.unwrap_or(0))
}

pub const BEHIND: u64 = 32_000;
/// 0 as measured, 1 normal, 2 load alone: the points from 3 ms before each mark to 60 ms behind it.
pub fn read(d: &[u8], how: u8, m: &[(u64, bool)]) -> Vec<Point> {
    let (mut de, mut p, mut o, mut v) = (Decoder::new(), Pairer::default(), vec![], Vec::new());
    p.plain = how == 0;
    p.alone((how == 2).then_some(0.0));
    let mut k = 0;
    let mut keep = |o: &mut Vec<Point>| for q in o.drain(..) {
        while k < m.len() && q.t > m[k].0 + BEHIND { k += 1; }
        if m[k..].iter().take_while(|m| q.t + 1300 > m.0).next().is_some() { v.push(q); }
    };
    for c in d.chunks(1 << 20) {
        de.feed(c);
        while let Some(f) = de.next_frame() {
            p.push_frame(&f, &mut o);
            keep(&mut o);
        }
    }
    p.flush(&mut o);
    keep(&mut o);
    v
}

/// The level of a stretch: only to say how big the step was and whether something is drawn.
pub fn level(v: &[Point], f: impl Fn(&Point) -> f64) -> f64 {
    let (s, n) = v.iter().filter(|p| p.ok).fold((0.0, 0), |q, p| (q.0 + f(p), q.1 + 1));
    s / n.max(1) as f64
}

pub struct Ends(pub f64, pub u64, pub f64, pub u64);
pub fn ends(v: &[Point], r: u8) -> Option<Ends> {
    let mut e = Ends(f64::MAX, 0, f64::MIN, 0);
    for p in v.iter().filter(|p| p.ok && p.range == r) {
        let x = p.amps * 1e6;
        if x < e.0 { (e.0, e.1) = (x, p.t); }
        if x > e.2 { (e.2, e.3) = (x, p.t); }
    }
    (e.0 <= e.2).then_some(e)
}

fn one(name: &str) -> String {
    let mut out = String::new();
    let Ok(d) = std::fs::read(name) else { return out };
    let free = std::env::var("VS_FREE").is_ok();
    let only = std::env::var("VS_MV").ok().map(|s| { let w: Vec<f64> = s.split(',').map(|x| x.parse().unwrap()).collect(); (w[0], w[1]) });
    let (mv, t0) = marks(&d);
    if mv.is_empty() { return out; }
    let (raw, now, load) = std::thread::scope(|s| {
        let (a, b) = (s.spawn(|| read(&d, 0, &mv)), s.spawn(|| read(&d, 1, &mv)));
        let c = if std::env::var("VS_TWO").is_ok() { read(&d, 1, &mv) } else { read(&d, 2, &mv) };
        (a.join().unwrap(), b.join().unwrap(), c)
    });
    if raw.is_empty() { return out; }
    if now.len() != raw.len() || load.len() != raw.len() { return format!("{name}: lengths differ\n"); }
    for (n, &(t, off)) in mv.iter().enumerate() {
        if off { continue; }
        let k = raw.partition_point(|p| p.t < t);
        let stop = mv.get(n + 1).map_or(u64::MAX, |x| x.0.saturating_sub(1200));
        let j = raw.partition_point(|p| p.t < (t + BEHIND).min(stop));
        if k < 1200 || j < k + 2000 { continue; }
        let i = k - 1200;
        let (v0, v1) = (level(&raw[i..k - 60], |p| p.volts), level(&raw[j - 400..j], |p| p.volts));
        let (a0, a1) = (level(&now[i..k - 800], |p| p.amps * 1e6), level(&now[j - 400..j], |p| p.amps * 1e6));
        let dv = (v1 - v0) * 1e3;
        let drawn = |a: f64, r: u8| a.abs() > [3.0, 60.0, 900.0][r.min(2) as usize];
        if free && (drawn(a0, raw[i].range) || drawn(a1, raw[j - 1].range)) || only.is_some_and(|o| dv.abs() < o.0 || dv.abs() > o.1) { continue; }
        let (lo, hi) = raw[i..j].iter().filter(|p| p.ok).fold((f64::MAX, f64::MIN), |q, p| (q.0.min(p.volts), q.1.max(p.volts)));
        out += &format!("{} {:.4}s {v0:.3}V {dv:+.1}mV OUT+ {lo:.4} {hi:.4} rest {a0:.1} {a1:.1}uA", name.rsplit('/').next().unwrap(), (t - t0) as f64 / 4e5);
        // VS_R: a resistor is connected: what is left over OUT+ / R, R from before the step and behind it. Steps where the two differ by over 5 % are left out.
        let ohm = std::env::var("VS_R").is_ok();
        let g = (a1 / v1 + a0 / v0) / 2.0;
        if ohm && (a0 < 20.0 || (a1 / v1 / g - 1.0).abs() > 0.05) { continue; }
        let less = |v: &[Point]| -> Vec<Point> { v[i..j].iter().map(|p| Point { amps: p.amps - if ohm { g * 1e-6 * p.volts } else { 0.0 }, ..*p }).collect() };
        let ms = |x: u64| (x as f64 - t as f64) / 400.0;
        for r in 0..3u8 {
            let s: Vec<String> = [&raw, &now, &load].iter().filter_map(|v| ends(&less(v), r)).map(|e| format!("{:.0}@{:.2} {:+.0}@{:.2}", e.0, ms(e.1), e.2, ms(e.3))).collect();
            if s.len() == 3 { out += &format!(" |{} raw {} now {} load {}", ["L", "M", "H"][r as usize], s[0], s[1], s[2]); }
        }
        out.push('\n');
    }
    out
}

fn main() {
    let mut a: Vec<String> = std::env::args().skip(1).collect();
    if a == ["-"] { a = std::io::stdin().lock().lines().map(|l| l.unwrap()).collect(); }
    let (next, say) = (AtomicUsize::new(0), Mutex::new(std::io::stdout()));
    std::thread::scope(|s| for _ in 0..2 { s.spawn(|| while let Some(n) = a.get(next.fetch_add(1, Ordering::Relaxed)) {
        let o = one(n);
        if !o.is_empty() { let mut w = say.lock().unwrap(); w.write_all(o.as_bytes()).unwrap(); w.flush().unwrap(); }
    }); });
}
