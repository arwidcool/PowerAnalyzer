//! UART receiver on sampled levels. Each bit is read in its middle, counted from the start edge.
//!
//! A reading that begins inside a byte does not know which falling edge is a start bit. Every edge that could be one is
//! followed, and a reading that meets a bad stop bit is dropped. Bytes come out once a single reading is left, or
//! after the line was idle for a whole byte: what was read before that could have begun inside a byte, so it is left out.

use super::{Event, Filter, Kind, Track, E_CUT, E_FRAME, E_PARITY, NONE, LOST};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Parity {
    None,
    Even,
    Odd,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Shape {
    pub bits: u32,
    pub parity: Parity,
    pub stop: u32,
    /// Idle is low.
    pub inverted: bool,
}
impl Shape {
    fn len(&self) -> u32 {
        1 + self.bits + (self.parity != Parity::None) as u32 + self.stop
    }
}

#[derive(Clone, Copy, PartialEq)]
struct Byte {
    /// Start edge.
    e: f64,
    /// Bit read next and its sample.
    i: u32,
    at: i64,
    v: u16,
    ones: u32,
    par: bool,
}
/// How the line is read.
#[derive(Clone, Copy)]
struct Wire {
    spb: f64,
    s: Shape,
    lane: u8,
}
#[derive(Clone)]
struct Rx {
    b: Option<Byte>,
    level: bool,
}

pub struct Uart {
    w: Wire,
    rx: Rx,
    sure: bool,
    hunt: Vec<(Rx, Vec<Event>)>,
    from: i64,
    /// Level and since when, while not sure.
    run: Option<(bool, i64)>,
    pub off: bool,
}

impl Rx {
    /// A stretch of one level. True when a byte ended with a bad stop bit.
    fn stretch(&mut self, a: i64, b: i64, l: bool, w: &Wire, out: &mut Vec<Event>) -> bool {
        let Wire { spb, s, lane } = *w;
        if self.b.is_none() && self.level && !l {
            // The edge lies between the sample before and this one.
            let e = a as f64 - 0.5;
            self.b = Some(Byte { e, i: 0, at: (e + 0.5 * spb).round() as i64, v: 0, ones: 0, par: false });
        }
        self.level = l;
        let par = (s.parity != Parity::None) as u32;
        while let Some(mut y) = self.b.filter(|y| y.at < b) {
            let ev = |kind, t1, err| Event { t0: y.e, t1, kind, lane, val: y.v, err, first: false };
            if y.i == 0 {
                if l {
                    self.b = None;
                    return false;
                }
            } else if y.i <= s.bits {
                y.v |= (l as u16) << (y.i - 1);
                y.ones += l as u32;
            } else if y.i <= s.bits + par {
                y.par = l;
            } else if !l {
                self.b = None;
                let kind = if y.v == 0 && !y.par { Kind::Break } else { Kind::Data };
                out.push(ev(kind, y.e + (y.i + 1) as f64 * spb, E_FRAME));
                return true;
            } else if y.i + 1 == s.len() {
                self.b = None;
                let odd = (y.ones + y.par as u32) & 1 != 0;
                let bad = match s.parity {
                    Parity::None => false,
                    Parity::Even => odd,
                    Parity::Odd => !odd,
                };
                out.push(ev(Kind::Data, y.e + s.len() as f64 * spb, if bad { E_PARITY } else { 0 }));
                return false;
            }
            y.i += 1;
            y.at = (y.e + (y.i as f64 + 0.5) * spb).round() as i64;
            self.b = Some(y);
        }
        false
    }
}

impl Uart {
    pub fn new(spb: f64, s: Shape, lane: u8) -> Uart {
        Uart { w: Wire { spb, s, lane }, rx: Rx { b: None, level: false }, sure: false, hunt: Vec::new(), from: 0, run: None, off: false }
    }

    pub fn stretch(&mut self, a: i64, b: i64, x: bool, out: &mut Vec<Event>) {
        if self.off || b <= a {
            return;
        }
        let l = x != self.w.s.inverted;
        if self.sure {
            self.rx.stretch(a, b, l, &self.w, out);
            return;
        }
        let fell = matches!(self.run, Some((true, _))) && !l;
        match self.run {
            None => {
                self.from = a;
                self.run = Some((l, a));
            }
            Some((was, _)) if was != l => self.run = Some((l, a)),
            _ => {}
        }
        let byte = self.w.s.len() as f64 * self.w.spb;
        let open = self.from as f64 + 2.0 * byte;
        if fell && (a as f64) < open && !self.hunt.iter().any(|h| h.0.b.is_none()) {
            self.hunt.push((Rx { b: None, level: true }, Vec::new()));
        }
        let w = self.w;
        self.hunt.retain_mut(|(rx, ev)| !rx.stretch(a, b, l, &w, ev));
        // Two readings with the same start bit are one from there on. What they read before differs: nobody knows.
        let mut i = 1;
        while i < self.hunt.len() {
            let e = self.hunt[i].0.b.map(|y| y.e);
            if let Some(j) = (0..i).find(|j| e.is_some() && self.hunt[*j].0.b.map(|y| y.e) == e) {
                self.hunt.remove(i);
                self.hunt[j].1.clear();
            } else {
                i += 1;
            }
        }
        let (level, since) = self.run.unwrap_or((l, a));
        let idle = level && (b - since) as f64 >= byte;
        if !idle && (b as f64) < open {
            return;
        }
        if idle {
            self.rx = Rx { b: None, level };
        } else if self.hunt.len() == 1 {
            // Every edge of two bytes was tried, the real start bit is among them.
            let (rx, ev) = self.hunt.remove(0);
            out.extend(ev);
            self.rx = rx;
        } else if self.hunt.is_empty() {
            // Data on the line and no way to read it.
            let kind = if !level && (b - since) as f64 >= byte { Kind::Break } else { Kind::Fault };
            out.push(Event { t0: self.from as f64, t1: b as f64, kind, lane: w.lane, val: 0, err: E_FRAME, first: false });
            self.rx = Rx { b: None, level };
        } else {
            return;
        }
        self.sure = true;
        self.hunt.clear();
    }

    /// Lost samples: start over.
    pub fn gap(&mut self, t: i64, out: &mut Vec<Event>) {
        if let Some(y) = self.rx.b.filter(|_| self.sure) {
            out.push(Event { t0: y.e, t1: (t as f64).max(y.e), kind: Kind::Fault, lane: self.w.lane, val: 0, err: E_CUT, first: false });
        }
        *self = Uart { off: self.off, ..Uart::new(self.w.spb, self.w.s, self.w.lane) };
    }
}

const USUAL: [f64; 17] = [300.0, 600.0, 1200.0, 2400.0, 4800.0, 9600.0, 14400.0, 19200.0, 28800.0, 31250.0, 38400.0, 57600.0, 74880.0,
    115200.0, 230400.0, 460800.0, 921600.0];
/// Pulses looked at, newest first.
const PULSES: usize = 20_000;

/// The speed from the lengths of the pulses: the slowest usual one that all of them are whole bits of and that gives
/// good bytes, else the one that fits the pulses best. None with too few pulses.
pub fn find_baud(track: &Track, lines: [Option<u8>; 2], shape: Shape, sps: f64) -> Option<f64> {
    let mut len: Vec<f64> = Vec::new();
    let mut thin = 0;
    for l in lines.into_iter().flatten() {
        // With single samples left out, and as they are.
        let (mut all, mut raw) = (Pulses::default(), Pulses::default());
        let mut f = Filter { mask: 1 << l, ..Default::default() };
        track.span(track.start(), track.end(), |a, b, s| {
            if s & (LOST | NONE) != 0 || s >> (8 + l) & 1 == 0 {
                f.stop(&mut |a, b, x| all.add(a, b, x >> l & 1));
                all.cut();
                raw.cut();
            } else {
                f.stretch(a, b, s as u8, &mut |a, b, x| all.add(a, b, x >> l & 1));
                raw.add(a, b, s as u8 >> l & 1);
            }
        });
        let one = raw.len.iter().filter(|r| **r == 1).count();
        // Many single samples are the signal itself.
        let q = if one * 5 > raw.len.len() { thin += 1; raw.len } else { all.len };
        len.extend(q.iter().rev().take(PULSES).map(|r| *r as f64));
    }
    if len.len() < 8 {
        return None;
    }
    len.sort_unstable_by(f64::total_cmp);
    let min = len[len.len() / 50];
    let fit = |t: f64| {
        let (mut s, mut n) = (0.0, 0.0);
        for r in &len {
            let k = (r / t).round().max(1.0);
            if k <= 9.0 {
                s += (r - k * t).abs();
                n += 1.0;
            }
        }
        if n > 0.0 { s / n } else { f64::INFINITY }
    };
    let mut good: Vec<(f64, f64)> = USUAL.iter().map(|b| (*b, sps / b)).filter(|(_, t)| *t <= min * 1.03 + 1.2).map(|(b, t)| (b, fit(t)))
        .filter(|(b, e)| *e < 0.7 + 0.025 * sps / b && sps / b >= 1.5).collect();
    // Of speeds close to each other the best fit goes first.
    let mut order: Vec<f64> = Vec::new();
    while !good.is_empty() {
        let b0 = good[0].0;
        let near = good.iter().take_while(|g| g.0 < b0 * 1.05).count();
        let k = (0..near).min_by(|a, b| good[*a].1.total_cmp(&good[*b].1)).unwrap_or(0);
        order.push(good[k].0);
        good.drain(..near);
    }
    let bad = |baud: f64| {
        let (mut n, mut bad, mut ev) = (0u32, 0u32, Vec::new());
        for l in lines.into_iter().flatten() {
            let mut u = Uart::new(sps / baud, shape, 0);
            let mut f = Filter { mask: if sps / baud >= 3.0 { 1 << l } else { 0 }, ..Default::default() };
            track.span((track.end() - (sps * 2.0) as i64).max(track.start()), track.end(), |a, b, s| {
                if s & (LOST | NONE) != 0 || s >> (8 + l) & 1 == 0 {
                    u.gap(a, &mut ev);
                } else {
                    f.stretch(a, b, s as u8, &mut |a, b, x| u.stretch(a, b, x >> l & 1 != 0, &mut ev));
                }
            });
        }
        for e in &ev {
            n += 1;
            bad += (e.err & (E_FRAME | E_PARITY) != 0) as u32;
        }
        if n == 0 { 1.0 } else { bad as f64 / n as f64 }
    };
    let mut best = (0.0, 1.0);
    for b in order {
        let q = bad(b);
        if best.0 == 0.0 || q < best.1 * 0.5 {
            best = (b, q);
        }
        if best.1 < 0.02 {
            return Some(best.0);
        }
    }
    // An unusual speed: the bit length that fits the pulses best.
    let mut t = min;
    if thin == 0 {
        for _ in 0..8 {
            let (mut a, mut b) = (0.0, 0.0);
            for r in &len {
                let k = (r / t).round().max(1.0);
                if k <= 9.0 {
                    a += r * k;
                    b += k * k;
                }
            }
            t = a / b;
        }
    }
    let own = (sps / t.max(1.0)).round();
    Some(if best.0 == 0.0 || bad(own) < best.1 * 0.5 { own } else { best.0 })
}

/// Lengths of whole pulses.
#[derive(Default)]
struct Pulses {
    len: Vec<i64>,
    now: Option<(u8, i64)>,
    whole: bool,
}
impl Pulses {
    fn add(&mut self, a: i64, b: i64, l: u8) {
        match &mut self.now {
            Some((v, n)) if *v == l => *n += b - a,
            Some((v, n)) => {
                if self.whole {
                    self.len.push(*n);
                }
                self.whole = true;
                (*v, *n) = (l, b - a);
            }
            None => self.now = Some((l, b - a)),
        }
    }
    fn cut(&mut self) {
        self.now = None;
        self.whole = false;
    }
}
