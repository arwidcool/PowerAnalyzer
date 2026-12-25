//! I2C on sampled levels. Bits count at the rise of SCL, start and stop are SDA changes while SCL stays high.
//! Nothing is read before the first start.

use super::{Event, Kind, E_CUT, E_NACK, E_SHORT, N_LAST};

pub struct I2c {
    sda: u8,
    scl: u8,
    was: Option<(bool, bool)>,
    /// Between start and stop.
    on: bool,
    /// The next byte is the address.
    addr: bool,
    read: bool,
    n: u32,
    v: u16,
    ack: bool,
    /// Last fall of SCL, and the start of the byte.
    fall: i64,
    t0: i64,
}

impl I2c {
    pub fn new(sda: u8, scl: u8) -> I2c {
        I2c { sda, scl, was: None, on: false, addr: false, read: false, n: 0, v: 0, ack: false, fall: 0, t0: 0 }
    }

    pub fn stretch(&mut self, a: i64, _b: i64, x: u8, out: &mut Vec<Event>) {
        let (c, d) = (x >> self.scl & 1 != 0, x >> self.sda & 1 != 0);
        let Some((c0, d0)) = self.was.replace((c, d)) else { return };
        if c && c0 && d != d0 {
            // The rise of SCL before a stop or a repeated start counted as one bit.
            if self.on && self.n > 1 {
                self.end(a, Kind::Fault, E_SHORT, out);
            }
            let kind = if d { Kind::Stop } else if self.on { Kind::Restart } else { Kind::Start };
            if !d || self.on {
                out.push(Event { t0: a as f64, t1: a as f64, kind, lane: 0, val: 0, err: 0, first: false });
            }
            self.on = !d;
            self.addr = !d;
            self.n = 0;
            self.v = 0;
            self.fall = a;
            return;
        }
        if !self.on {
            return;
        }
        if c && !c0 {
            if self.n == 0 {
                self.t0 = self.fall;
            }
            if self.n < 8 {
                self.v = self.v << 1 | d as u16;
            } else {
                self.ack = !d;
            }
            self.n += 1;
        } else if !c && c0 {
            self.fall = a;
            if self.n == 9 {
                let kind = if !self.addr { Kind::Data } else if self.v & 1 != 0 { Kind::AddrRead } else { Kind::AddrWrite };
                let err = if self.ack { 0 } else if self.read && !self.addr { N_LAST } else { E_NACK };
                if self.addr {
                    self.read = self.v & 1 != 0;
                    self.v >>= 1;
                }
                self.end(a, kind, err, out);
                self.addr = false;
            }
        }
    }

    fn end(&mut self, t: i64, kind: Kind, err: u8, out: &mut Vec<Event>) {
        let val = if kind == Kind::Fault { 0 } else { self.v };
        out.push(Event { t0: self.t0 as f64, t1: t as f64, kind, lane: 0, val, err, first: false });
        self.n = 0;
        self.v = 0;
    }

    /// Lost samples: wait for the next start.
    pub fn gap(&mut self, t: i64, out: &mut Vec<Event>) {
        if self.on {
            if self.n == 0 {
                self.t0 = self.fall;
            }
            self.end(t, Kind::Fault, E_CUT, out);
        }
        *self = I2c::new(self.sda, self.scl);
    }
}
