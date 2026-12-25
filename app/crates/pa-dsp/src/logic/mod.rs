//! Logic lines D0 to D7: the levels as changes in time, columns for the plot, and the UART, I2C and SPI decoders.
//!
//! - A sample that was lost or has no logic block is never a level: decoders stop there and start again.
//! - Changes back within one sample are left out of the decoding where a bit is longer than that. They are counted
//!   and stay on the traces.

pub mod i2c;
pub mod spi;
pub mod uart;

use std::collections::VecDeque;

/// State bits of a stretch: levels in 0 to 7, which lines are real in 8 to 15.
pub const LOST: u32 = 1 << 16;
pub const NONE: u32 = 1 << 17;
const NO_LEVEL: u32 = LOST | NONE;

/// A decoded item. Times in samples.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Event {
    pub t0: f64,
    pub t1: f64,
    pub kind: Kind,
    /// UART: 0 TX pin, 1 RX pin. SPI: 0 MOSI, 1 MISO. I2C: 0.
    pub lane: u8,
    pub val: u16,
    pub err: u8,
    /// SPI: the first after CS became active, or after a pause of the clock without CS.
    pub first: bool,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Kind {
    Data = 0,
    Start = 1,
    Restart = 2,
    Stop = 3,
    AddrWrite = 4,
    AddrRead = 5,
    Break = 6,
    /// Something that is no byte: the error says what.
    Fault = 7,
}
pub const E_FRAME: u8 = 1;
pub const E_PARITY: u8 = 2;
/// No acknowledge.
pub const E_NACK: u8 = 4;
/// The byte ended early.
pub const E_SHORT: u8 = 8;
/// Lost samples inside the byte.
pub const E_CUT: u8 = 16;
/// The clock idles at the other level than the SPI mode says.
pub const E_CLOCK: u8 = 32;
/// Not an error: the last byte of an I2C read, which the master does not acknowledge.
pub const N_LAST: u8 = 64;
pub const ERRORS: u8 = 63;

/// The levels as a list of changes. Each entry packs its time and state.
pub struct Track {
    e: VecDeque<i64>,
    /// Entries dropped from the front.
    base: u64,
    end: i64,
    max: usize,
    /// Entries were dropped because there were too many.
    pub full: bool,
}
#[inline]
fn pack(t: i64, s: u32) -> i64 {
    (t << 18) | s as i64
}
#[inline]
fn split(x: i64) -> (i64, u32) {
    (x >> 18, (x & 0x3FFFF) as u32)
}

/// Where a reader of the track is.
#[derive(Clone, Copy, Default)]
struct Cursor {
    idx: u64,
    t: i64,
}

impl Track {
    pub fn new(max: usize) -> Track {
        Track { e: VecDeque::new(), base: 0, end: 0, max: max.max(2), full: false }
    }
    pub fn clear(&mut self) {
        self.base += self.e.len() as u64;
        self.e.clear();
        self.full = false;
    }
    pub fn is_empty(&self) -> bool {
        self.e.is_empty()
    }
    pub fn start(&self) -> i64 {
        self.e.front().map_or(self.end, |x| split(*x).0)
    }
    pub fn end(&self) -> i64 {
        self.end
    }
    pub fn changes(&self) -> usize {
        self.e.len()
    }
    fn add(&mut self, t: i64, s: u32) {
        if self.e.back().is_some_and(|x| split(*x).1 == s) {
            return;
        }
        if self.e.len() == self.max {
            self.e.pop_front();
            self.base += 1;
            self.full = true;
        }
        self.e.push_back(pack(t, s));
    }
    /// Samples between the end and `t` were lost.
    fn reach(&mut self, t: i64) {
        if self.e.is_empty() {
            self.end = t;
        } else if t > self.end {
            self.add(self.end, LOST);
            self.end = t;
        }
    }
    /// One byte per sample from `t` on.
    pub fn push(&mut self, t: i64, mask: u8, b: &[u8]) {
        self.reach(t);
        let m = (mask as u32) << 8;
        let mut i = 0;
        while i < b.len() {
            let v = b[i];
            let n = b[i..].iter().position(|x| *x != v).unwrap_or(b.len() - i);
            self.add(self.end, m | (v & mask) as u32);
            self.end += n as i64;
            i += n;
        }
    }
    /// `n` samples from `t` on came without a logic block.
    pub fn push_none(&mut self, t: i64, n: i64) {
        self.reach(t);
        if n > 0 {
            self.add(self.end, NONE);
            self.end += n;
        }
    }
    /// Samples are missing here, nobody knows how many.
    pub fn hole(&mut self) {
        if !self.e.is_empty() {
            self.add(self.end, LOST);
        }
    }
    /// Forget what ended before `t`.
    pub fn prune(&mut self, t: i64) {
        while self.e.len() > 1 && split(self.e[1]).0 <= t {
            self.e.pop_front();
            self.base += 1;
        }
    }

    /// Stretches from the cursor to the end. A hole comes as a stretch without length.
    fn read(&self, c: &mut Cursor, mut f: impl FnMut(i64, i64, u32)) {
        c.idx = c.idx.max(self.base);
        loop {
            let i = (c.idx - self.base) as usize;
            let Some(&x) = self.e.get(i) else { return };
            let (t, s) = split(x);
            let next = self.e.get(i + 1).map(|n| split(*n).0);
            let (a, b) = (t.max(c.t), next.unwrap_or(self.end));
            if b > a || (next.is_some() && t == b) {
                f(a, b, s);
            }
            c.t = c.t.max(b);
            if next.is_none() {
                return;
            }
            c.idx += 1;
        }
    }
    /// Stretches of `from` up to `to`.
    pub fn span(&self, from: i64, to: i64, mut f: impl FnMut(i64, i64, u32)) {
        let mut i = self.e.partition_point(|x| split(*x).0 <= from).saturating_sub(1);
        while let Some(&x) = self.e.get(i) {
            let (t, s) = split(x);
            if t >= to {
                return;
            }
            let b = self.e.get(i + 1).map_or(self.end, |n| split(*n).0);
            let (a, b) = (t.max(from), b.min(to));
            if b > a || s & LOST != 0 {
                f(a, b.max(a), s);
            }
            i += 1;
        }
    }

    /// Columns of `per` samples from sample `from`: lines that were high, lines that were low, bit 0 of `flag` lost
    /// samples, bit 1 samples without logic. A line in neither was not sampled.
    pub fn columns(&self, from: f64, per: f64, high: &mut [u8], low: &mut [u8], flag: &mut [u8]) {
        let n = high.len().min(low.len()).min(flag.len());
        high.fill(0);
        low.fill(0);
        flag.fill(0);
        if n == 0 || per.is_nan() || per <= 0.0 {
            return;
        }
        let col = |t: i64| ((t as f64 - from) / per + 1e-9).floor();
        self.span(from.floor() as i64, (from + per * n as f64).ceil() as i64, |a, b, s| {
            let c0 = col(a).max(0.0) as usize;
            let c1 = col((b - 1).max(a)).min(n as f64 - 1.0);
            if c1 < 0.0 {
                return;
            }
            for c in c0..=c1 as usize {
                if s & NO_LEVEL != 0 {
                    flag[c] |= if s & LOST != 0 { 1 } else { 2 };
                } else {
                    let (v, m) = (s as u8, (s >> 8) as u8);
                    high[c] |= v & m;
                    low[c] |= !v & m;
                }
            }
        });
    }

    /// The level byte of each sample from `from` on. `ok`: the lines that are real, 0 without data.
    pub fn levels(&self, from: i64, out: &mut [u8], ok: &mut [u8]) {
        ok.fill(0);
        let n = out.len().min(ok.len()) as i64;
        self.span(from, from + n, |a, b, s| {
            let r = (a - from) as usize..(b - from) as usize;
            if s & NO_LEVEL == 0 {
                out[r.clone()].fill(s as u8);
                ok[r].fill((s >> 8) as u8);
            }
        });
    }

    /// Share of the time each line was high in steps of `per` samples, eight numbers a step. NaN without data.
    pub fn shares(&self, from: f64, per: f64, out: &mut [f32]) {
        let n = out.len() / 8;
        out.fill(f32::NAN);
        for (c, o) in out.as_chunks_mut::<8>().0.iter_mut().enumerate().take(n) {
            let (a, b) = ((from + c as f64 * per).ceil() as i64, (from + (c + 1) as f64 * per).ceil() as i64);
            let (mut hi, mut all) = ([0i64; 8], [0i64; 8]);
            self.span(a, b, |a, b, s| {
                if s & NO_LEVEL == 0 {
                    for l in 0..8 {
                        if s >> (8 + l) & 1 != 0 {
                            all[l] += b - a;
                            hi[l] += (b - a) * (s >> l & 1) as i64;
                        }
                    }
                }
            });
            for l in 0..8 {
                if all[l] > 0 {
                    o[l] = hi[l] as f32 / all[l] as f32;
                }
            }
        }
    }
}

/// Leaves out changes that go back after one sample, on the lines in `mask`.
#[derive(Default)]
pub struct Filter {
    pub mask: u8,
    f: u8,
    on: bool,
    held: Option<(i64, u8)>,
    pub glitches: u64,
}
impl Filter {
    fn one(&mut self, t: i64, x: u8, next: u8, f: &mut impl FnMut(i64, i64, u8)) {
        let back = (x ^ self.f) & self.mask & !(next ^ self.f);
        self.glitches += back.count_ones() as u64;
        self.f = x ^ back;
        f(t, t + 1, self.f);
    }
    /// The last sample is kept back until the one after it is known.
    pub fn stretch(&mut self, a: i64, b: i64, x: u8, f: &mut impl FnMut(i64, i64, u8)) {
        if b <= a {
            return;
        }
        if let Some((t, h)) = self.held.take() {
            self.one(t, h, x, f);
        }
        if !self.on {
            self.f = x;
            self.on = true;
        }
        if b - a > 1 {
            self.one(a, x, x, f);
            if b - a > 2 {
                f(a + 1, b - 1, x);
            }
        }
        self.held = Some((b - 1, x));
    }
    pub fn stop(&mut self, f: &mut impl FnMut(i64, i64, u8)) {
        if let Some((t, h)) = self.held.take() {
            self.one(t, h, h, f);
        }
        self.on = false;
    }
}

/// Usual length of the high and low time of a clock line.
#[derive(Default)]
struct Clock {
    line: u8,
    runs: [VecDeque<u32>; 2],
    now: Option<(bool, i64)>,
    whole: bool,
}
impl Clock {
    const KEEP: usize = 1024;
    fn stretch(&mut self, a: i64, b: i64, s: u32) {
        if s & NO_LEVEL != 0 || s >> (8 + self.line) & 1 == 0 {
            self.now = None;
            self.whole = false;
            return;
        }
        let v = s >> self.line & 1 != 0;
        match &mut self.now {
            Some((l, n)) if *l == v => *n += b - a,
            Some((l, n)) => {
                if self.whole {
                    let q = &mut self.runs[*l as usize];
                    if q.len() == Self::KEEP {
                        q.pop_front();
                    }
                    q.push_back((*n).min(u32::MAX as i64) as u32);
                }
                self.whole = true;
                self.now = Some((v, b - a));
            }
            None => self.now = Some((v, b - a)),
        }
    }
    /// Median low and high time, samples.
    fn half(&self) -> Option<(f64, f64)> {
        let med = |q: &VecDeque<u32>| {
            if q.len() < 4 {
                return None;
            }
            let mut v: Vec<u32> = q.iter().copied().collect();
            let k = v.len() / 2;
            Some(*v.select_nth_unstable(k).1 as f64)
        };
        Some((med(&self.runs[0])?, med(&self.runs[1])?))
    }
    /// Mean period of the clocks near the usual one: the median alone is a whole number of samples.
    fn period(&self) -> Option<f64> {
        let (l, h) = self.half()?;
        let mean = |q: &VecDeque<u32>, m: f64| {
            let (mut s, mut n) = (0.0, 0.0);
            for r in q.iter().map(|r| *r as f64).filter(|r| (r - m).abs() <= (m * 0.5).max(1.0)) {
                s += r;
                n += 1.0;
            }
            s / n
        };
        Some(mean(&self.runs[0], l) + mean(&self.runs[1], h))
    }
}

/// What to decode. Lines are 0 to 7.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Config {
    Off,
    /// `baud` 0: found from the pulses.
    Uart { tx: Option<u8>, rx: Option<u8>, baud: f64, frame: uart::Shape },
    I2c { sda: u8, scl: u8 },
    Spi { cs: Option<u8>, sck: u8, miso: Option<u8>, mosi: Option<u8>, set: spi::Setup },
}
enum Dec {
    Off,
    Uart([Option<(u8, uart::Uart)>; 2]),
    I2c(i2c::I2c),
    Spi(spi::Spi),
}

/// The lines with their decoder. More samples may come at any time.
pub struct Logic {
    pub track: Track,
    sps: f64,
    cfg: Config,
    dec: Dec,
    filter: Filter,
    clock: Clock,
    clock_at: Cursor,
    at: Cursor,
    events: VecDeque<Event>,
    longest: f64,
    /// Speed used for UART, 0 while not known.
    baud: f64,
    tried: i64,
    new: Vec<Event>,
}
const EVENTS_MAX: usize = 1 << 20;

impl Logic {
    pub fn new(sps: f64, max_changes: usize) -> Logic {
        Logic {
            track: Track::new(max_changes), sps, cfg: Config::Off, dec: Dec::Off, filter: Filter::default(), clock: Clock::default(),
            clock_at: Cursor::default(), at: Cursor::default(), events: VecDeque::new(), longest: 0.0, baud: 0.0, tried: i64::MIN,
            new: Vec::new(),
        }
    }
    /// All samples and results go.
    pub fn clear(&mut self) {
        self.track.clear();
        self.redo();
    }
    pub fn set(&mut self, cfg: Config) {
        self.cfg = cfg;
        self.baud = match cfg {
            Config::Uart { baud, .. } => baud,
            _ => 0.0,
        };
        self.tried = i64::MIN;
        self.redo();
        self.advance();
    }
    fn redo(&mut self) {
        self.events.clear();
        self.longest = 0.0;
        self.at = Cursor { idx: 0, t: i64::MIN };
        self.clock_at = self.at;
        self.filter = Filter::default();
        self.clock = Clock::default();
        self.dec = match self.cfg {
            Config::Off => Dec::Off,
            Config::Uart { tx, rx, frame, .. } if self.baud > 0.0 => {
                let u = |l: Option<u8>, lane| l.map(|l| (l, uart::Uart::new(self.sps / self.baud, frame, lane)));
                Dec::Uart([u(tx, 0), u(rx, 1)])
            }
            Config::Uart { .. } => Dec::Off,
            Config::I2c { sda, scl } => Dec::I2c(i2c::I2c::new(sda, scl)),
            Config::Spi { cs, sck, miso, mosi, set } => Dec::Spi(spi::Spi::new(cs, sck, miso, mosi, set)),
        };
        let bit = |l: Option<u8>| l.map_or(0, |l| 1u8 << l);
        match self.cfg {
            // Below 3 samples a bit a single sample can be a bit.
            Config::Uart { tx, rx, .. } if self.baud > 0.0 && self.sps / self.baud >= 3.0 => self.filter.mask = bit(tx) | bit(rx),
            Config::I2c { scl, .. } => self.clock.line = scl,
            Config::Spi { sck, .. } => self.clock.line = sck,
            _ => {}
        }
    }

    /// Finds the speed when it is not set, and again when most of the newest bytes are bad.
    fn find_speed(&mut self) {
        let Config::Uart { tx, rx, baud, frame } = self.cfg else { return };
        let wait = if self.baud > 0.0 { self.sps / 10.0 } else { self.sps / 100.0 };
        if baud > 0.0 || self.track.end() < self.tried.saturating_add(wait as i64) {
            return;
        }
        if self.baud > 0.0 {
            let last = self.events.iter().rev().take(40);
            let (n, bad) = last.fold((0, 0), |(n, b), e| (n + 1, b + (e.err & (E_FRAME | E_PARITY) != 0) as u32));
            if n < 8 || bad * 10 < n * 3 {
                return;
            }
        }
        self.tried = self.track.end();
        if let Some(b) = uart::find_baud(&self.track, [tx, rx], frame, self.sps) {
            if (b / self.baud - 1.0).abs() > 0.01 || self.baud == 0.0 {
                self.baud = b;
                self.redo();
            }
        }
    }

    /// Decodes what came since the last call.
    pub fn advance(&mut self) {
        self.find_speed();
        if matches!(self.dec, Dec::Off) {
            return;
        }
        if matches!(self.dec, Dec::I2c(_) | Dec::Spi(_)) {
            let c = &mut self.clock;
            self.track.read(&mut self.clock_at, |a, b, s| c.stretch(a, b, s));
            // One sample is a glitch only where a clock half is clearly longer.
            let long = c.half().is_some_and(|(l, h)| l.min(h) >= 4.0);
            self.filter.mask = if long { 0xFF } else { 0 };
            if let (Dec::Spi(d), Some(p)) = (&mut self.dec, c.period()) {
                d.period = p;
            }
        }
        let need = match self.cfg {
            Config::I2c { sda, scl } => 1u32 << sda | 1 << scl,
            Config::Spi { cs, sck, .. } => 1u32 << sck | cs.map_or(0, |c| 1 << c),
            _ => 0,
        };
        let (dec, filter, out) = (&mut self.dec, &mut self.filter, &mut self.new);
        let give = |dec: &mut Dec, out: &mut Vec<Event>, a: i64, b: i64, x: u8| match dec {
            Dec::Uart(u) => {
                for (l, d) in u.iter_mut().flatten() {
                    d.stretch(a, b, x >> *l & 1 != 0, out);
                }
            }
            Dec::I2c(d) => d.stretch(a, b, x, out),
            Dec::Spi(d) => d.stretch(a, b, x, out),
            Dec::Off => {}
        };
        self.track.read(&mut self.at, |a, b, s| {
            if s & NO_LEVEL != 0 || (s >> 8) & need != need {
                filter.stop(&mut |a, b, x| give(dec, out, a, b, x));
                match dec {
                    Dec::Uart(u) => u.iter_mut().flatten().for_each(|(_, d)| d.gap(a, out)),
                    Dec::I2c(d) => d.gap(a, out),
                    Dec::Spi(d) => d.gap(a, out),
                    Dec::Off => {}
                }
                return;
            }
            // A UART line that is not sampled reads nothing.
            if let Dec::Uart(u) = dec {
                for (l, d) in u.iter_mut().flatten() {
                    if s >> (8 + *l) & 1 == 0 {
                        d.gap(a, out);
                        d.off = true;
                    } else {
                        d.off = false;
                    }
                }
            }
            filter.stretch(a, b, s as u8, &mut |a, b, x| give(dec, out, a, b, x));
        });
        for e in self.new.drain(..) {
            self.longest = self.longest.max(e.t1 - e.t0);
            let mut k = self.events.len();
            while k > 0 && self.events[k - 1].t0 > e.t0 {
                k -= 1;
            }
            self.events.insert(k, e);
        }
        while self.events.len() > EVENTS_MAX {
            self.events.pop_front();
        }
    }

    /// Forget samples and results before `t`.
    pub fn prune(&mut self, t: i64) {
        self.track.prune(t);
        while self.events.front().is_some_and(|e| e.t1 < t as f64) {
            self.events.pop_front();
        }
    }

    fn range(&self, a: f64, b: f64) -> (usize, usize) {
        let i = self.events.partition_point(|e| e.t0 < a - self.longest);
        (i, self.events.partition_point(|e| e.t0 < b))
    }
    /// Results that touch `a` to `b`, in order of time.
    pub fn events(&self, a: f64, b: f64) -> impl Iterator<Item = &Event> {
        let (i, j) = self.range(a, b);
        self.events.range(i..j.max(i)).filter(move |e| e.t1 >= a)
    }
    /// Per column: 1 something decoded, 2 with an error. `lane` as in `Event`.
    pub fn band(&self, from: f64, per: f64, lane: u8, out: &mut [u8]) {
        out.fill(0);
        let n = out.len() as f64;
        for e in self.events(from, from + per * n).filter(|e| e.lane == lane) {
            let c = |t: f64| ((t - from) / per).floor().clamp(0.0, n - 1.0) as usize;
            let v = if e.err & ERRORS != 0 { 2 } else { 1 };
            for o in &mut out[c(e.t0)..=c(e.t1)] {
                *o = v.max(*o);
            }
        }
    }
    /// UART speed used, 0 while not known.
    pub fn speed(&self) -> f64 {
        self.baud
    }
    /// Clock of I2C or SPI in Hz, 0 while not known.
    pub fn clock(&self) -> f64 {
        self.clock.period().map_or(0.0, |p| self.sps / p)
    }
    /// Changes of one sample left out.
    pub fn glitches(&self) -> u64 {
        self.filter.glitches
    }
}
