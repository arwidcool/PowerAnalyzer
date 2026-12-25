//! SPI on sampled levels, both data lines at once. With CS a byte starts where CS becomes active. Without CS it starts
//! after a pause of the clock.

use super::{Event, Kind, E_CLOCK, E_CUT, E_SHORT};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Setup {
    /// 0 to 3: bit 1 the clock idles high, bit 0 data is read at the second edge.
    pub mode: u8,
    pub msb: bool,
    pub cs_high: bool,
}

pub struct Spi {
    cs: Option<u8>,
    sck: u8,
    lines: [Option<u8>; 2],
    s: Setup,
    /// Usual clock period, samples, 0 while not known.
    pub period: f64,
    was: Option<(bool, bool)>,
    /// The start of a byte is known.
    on: bool,
    /// No byte has ended since.
    first: bool,
    n: u32,
    v: [u16; 2],
    t0: i64,
    t1: i64,
    /// Last change of the clock.
    edge: i64,
}
/// Clock periods without a change that count as a pause.
const PAUSE: f64 = 3.0;

impl Spi {
    pub fn new(cs: Option<u8>, sck: u8, miso: Option<u8>, mosi: Option<u8>, s: Setup) -> Spi {
        Spi { cs, sck, lines: [mosi, miso], s, period: 0.0, was: None, on: false, first: false, n: 0, v: [0; 2], t0: 0, t1: 0, edge: i64::MIN }
    }
    fn each(&self, mut f: impl FnMut(u8, u16)) {
        for (l, p) in self.lines.iter().enumerate() {
            if p.is_some() {
                f(l as u8, self.v[l]);
            }
        }
    }
    fn fault(&mut self, t: i64, err: u8, out: &mut Vec<Event>) {
        let t0 = if self.n > 0 { self.t0 } else { t } as f64;
        let first = std::mem::take(&mut self.first);
        self.each(|lane, _| out.push(Event { t0, t1: t as f64, kind: Kind::Fault, lane, val: 0, err, first }));
        self.n = 0;
        self.v = [0; 2];
    }

    pub fn stretch(&mut self, a: i64, b: i64, x: u8, out: &mut Vec<Event>) {
        let ck = x >> self.sck & 1 != 0;
        let act = self.cs.is_none_or(|c| (x >> c & 1 != 0) == self.s.cs_high);
        let Some((ck0, act0)) = self.was.replace((ck, act)) else {
            self.edge = a;
            self.pause(b, out);
            return;
        };
        if self.cs.is_some() && act != act0 {
            if !act {
                if self.n > 0 {
                    self.fault(a, E_SHORT, out);
                }
                self.on = false;
            } else {
                self.on = true;
                self.first = true;
                self.n = 0;
                self.v = [0; 2];
                if ck0 != (self.s.mode & 2 != 0) {
                    self.fault(a, E_CLOCK, out);
                }
            }
        }
        if ck != ck0 {
            self.edge = a;
            // Modes 0 and 3 read at the rise, 1 and 2 at the fall.
            if self.on && act && ck == matches!(self.s.mode, 0 | 3) {
                if self.n == 0 {
                    self.t0 = a;
                }
                self.t1 = a;
                for (v, l) in self.v.iter_mut().zip(self.lines) {
                    let d = l.is_some_and(|l| x >> l & 1 != 0) as u16;
                    *v |= d << if self.s.msb { 7 - self.n } else { self.n };
                }
                self.n += 1;
                if self.n == 8 {
                    let half = (self.t1 - self.t0) as f64 / 14.0;
                    let (t0, t1) = (self.t0 as f64 - half, self.t1 as f64 + half);
                    let first = std::mem::take(&mut self.first);
                    self.each(|lane, val| out.push(Event { t0, t1, kind: Kind::Data, lane, val, err: 0, first }));
                    self.n = 0;
                    self.v = [0; 2];
                }
            }
        }
        self.pause(b, out);
    }

    fn pause(&mut self, b: i64, out: &mut Vec<Event>) {
        if self.cs.is_none() && self.period > 0.0 && (b - self.edge) as f64 > PAUSE * self.period {
            if self.n > 0 {
                self.fault(self.edge, E_SHORT, out);
            }
            self.on = true;
            self.first = true;
        }
    }

    /// Lost samples: wait for CS or a pause.
    pub fn gap(&mut self, t: i64, out: &mut Vec<Event>) {
        if self.on && (self.n > 0 || (self.cs.is_some() && self.was.is_some_and(|w| w.1))) {
            self.fault(t, E_CUT, out);
        }
        *self = Spi { period: self.period, ..Spi::new(self.cs, self.sck, self.lines[1], self.lines[0], self.s) };
    }
}
