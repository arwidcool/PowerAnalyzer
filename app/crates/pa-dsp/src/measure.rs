//! Measurements over a span of raw samples: mean, RMS, min, max, frequency, share above a level, rise, fall and
//! settling. The samples are read up to three times, so a span of any length needs no memory: the figures, then the
//! edges at the middle level, then the one edge in detail. Nothing is measured across a gap.

use crate::stats::Sum;

/// Why a time is not given.
pub const OK: f64 = 0.0;
pub const NO_CLEAR_EDGE: f64 = 1.0;
pub const NO_EDGE: f64 = 2.0;
pub const MANY: f64 = 3.0;
pub const LOST: f64 = 4.0;
pub const CUT_OFF: f64 = 5.0;
pub const NOT_SETTLED: f64 = 6.0;
pub const NOT_MEASURED: f64 = 7.0;

const BINS: usize = 1000;
/// Numbers per channel in `Channel::out`.
pub const OUT: usize = 18;

/// Times from the 10 % to the 90 % level of one edge. A falling edge is read upside down.
#[derive(Clone, Copy)]
struct Edge {
    sign: f64,
    mid_at: f64,
    l10: f64,
    l90: f64,
    t10: f64,
    t90: f64,
    prev: f64,
}

impl Edge {
    fn push(&mut self, k: f64, x: f64) {
        let x = x * self.sign;
        if x >= self.l10 && self.prev < self.l10 && k - 1.0 <= self.mid_at {
            self.t10 = k - (x - self.l10) / (x - self.prev);
        }
        if self.t90.is_nan() && k >= self.mid_at && x >= self.l90 && self.prev < self.l90 {
            self.t90 = k - (x - self.l90) / (x - self.prev);
        }
        self.prev = x;
    }
}

#[derive(Clone)]
pub struct Channel {
    pub n: u64,
    sum: Sum,
    sq: Sum,
    pub min: f64,
    pub max: f64,
    /// Smallest step the converter can show at the largest value.
    pub quantum: f64,
    /// Level for the share above, NaN: the middle.
    pub level: f64,
    // second pass
    mid: f64,
    hyst: f64,
    hist: Vec<u64>,
    above: u64,
    /// -1 low, 1 high, 0 not known yet.
    state: i8,
    prev: f64,
    up_at: f64,
    down_at: f64,
    pub rises: u64,
    pub falls: u64,
    rise_at: f64,
    fall_at: f64,
    /// Last rise of this stretch without a gap, and the whole periods measured.
    last_rise: f64,
    periods: u64,
    period_sum: f64,
    end_sum: Sum,
    end_n: u64,
    // third pass
    rise: Option<Edge>,
    fall: Option<Edge>,
    end: f64,
    band: f64,
    last_out: f64,
}

impl Channel {
    pub fn new(level: f64) -> Channel {
        Channel {
            n: 0, sum: Sum::default(), sq: Sum::default(), min: f64::INFINITY, max: f64::NEG_INFINITY, quantum: 0.0, level,
            mid: f64::NAN, hyst: 0.0, hist: Vec::new(), above: 0, state: 0, prev: f64::NAN, up_at: f64::NAN, down_at: f64::NAN,
            rises: 0, falls: 0, rise_at: f64::NAN, fall_at: f64::NAN, last_rise: f64::NAN, periods: 0, period_sum: 0.0,
            end_sum: Sum::default(), end_n: 0, rise: None, fall: None, end: f64::NAN, band: 0.0, last_out: f64::NAN,
        }
    }

    pub fn mean(&self) -> f64 {
        if self.n == 0 { f64::NAN } else { self.sum.get() / self.n as f64 }
    }
    pub fn rms(&self) -> f64 {
        if self.n == 0 { f64::NAN } else { (self.sq.get() / self.n as f64).sqrt() }
    }

    fn first(&mut self, x: f64) {
        self.n += 1;
        self.sum.add(x);
        self.sq.add(x * x);
        self.min = self.min.min(x);
        self.max = self.max.max(x);
    }

    fn plan_second(&mut self) {
        let pp = self.max - self.min;
        self.mid = self.min + pp / 2.0;
        self.hyst = pp / 10.0;
        self.hist = vec![0; BINS];
        if self.level.is_nan() {
            self.level = self.mid;
        }
    }

    fn second(&mut self, k: f64, x: f64, in_end: bool) {
        let pp = self.max - self.min;
        if x > self.level {
            self.above += 1;
        }
        if in_end {
            self.end_sum.add(x);
            self.end_n += 1;
        }
        if pp <= 0.0 {
            return;
        }
        self.hist[(((x - self.min) / pp * BINS as f64) as usize).min(BINS - 1)] += 1;
        let p = self.prev;
        self.prev = x;
        if p < self.mid && x >= self.mid {
            self.up_at = k - (x - self.mid) / (x - p);
        }
        if p > self.mid && x <= self.mid {
            self.down_at = k - (self.mid - x) / (p - x);
        }
        if x >= self.mid + self.hyst {
            if self.state < 0 {
                self.rises += 1;
                self.rise_at = self.up_at;
                if !self.last_rise.is_nan() {
                    self.periods += 1;
                    self.period_sum += self.up_at - self.last_rise;
                }
                self.last_rise = self.up_at;
            }
            self.state = 1;
        } else if x <= self.mid - self.hyst {
            if self.state > 0 {
                self.falls += 1;
                self.fall_at = self.down_at;
            }
            self.state = -1;
        }
    }

    fn gap(&mut self) {
        self.state = 0;
        self.prev = f64::NAN;
        self.last_rise = f64::NAN;
    }

    /// Noise spends its time around the middle, a signal with levels does not. A fifth of the samples has to lie in
    /// the outer fifths, and the swing has to be at least 8 converter steps.
    pub fn clear(&self) -> bool {
        let pp = self.max - self.min;
        if !(pp >= 8.0 * self.quantum && pp > 0.0) || self.hist.is_empty() {
            return false;
        }
        let f = BINS / 5;
        let outer: u64 = self.hist[..f].iter().chain(&self.hist[BINS - f..]).sum();
        outer as f64 >= 0.2 * self.n as f64
    }

    /// The level most samples sit on in the lower or the upper 40 %: the fullest stretch of 5 %.
    fn plateau(&self, upper: bool) -> f64 {
        let (a, b, w) = if upper { (BINS * 6 / 10, BINS, BINS / 20) } else { (0, BINS * 4 / 10, BINS / 20) };
        let mut best = (0u64, a);
        for s in a..=b - w {
            let c: u64 = self.hist[s..s + w].iter().sum();
            if c > best.0 {
                best = (c, s);
            }
        }
        let (mut n, mut m) = (0.0, 0.0);
        for j in best.1..best.1 + w {
            n += self.hist[j] as f64;
            m += self.hist[j] as f64 * (j as f64 + 0.5);
        }
        if n == 0.0 {
            return f64::NAN;
        }
        self.min + m / n / BINS as f64 * (self.max - self.min)
    }

    /// Plans the third pass. False: nothing to look at.
    fn plan_third(&mut self) -> bool {
        if !self.clear() {
            return false;
        }
        let (lo, hi) = (self.plateau(false), self.plateau(true));
        if hi <= lo || hi.is_nan() || lo.is_nan() {
            return false;
        }
        let edge = |sign: f64, mid_at: f64| {
            let (from, to) = if sign > 0.0 { (lo, hi) } else { (-hi, -lo) };
            Edge { sign, mid_at, l10: from + 0.1 * (to - from), l90: from + 0.9 * (to - from), t10: f64::NAN, t90: f64::NAN, prev: f64::NAN }
        };
        self.rise = (self.rises == 1).then(|| edge(1.0, self.rise_at));
        self.fall = (self.falls == 1).then(|| edge(-1.0, self.fall_at));
        self.end = if self.end_n > 0 { self.end_sum.get() / self.end_n as f64 } else { f64::NAN };
        self.band = 0.01 * (hi - lo);
        self.rise.is_some() || self.fall.is_some()
    }

    fn third(&mut self, k: f64, x: f64) {
        for e in [&mut self.rise, &mut self.fall].into_iter().flatten() {
            e.push(k, x);
        }
        if (x - self.end).abs() > self.band {
            self.last_out = k;
        }
    }

    /// n, mean, rms, min, max, clear, rises, falls, periods, frequency, share above, level, then rise, fall and
    /// settling as seconds and reason.
    fn out(&self, missing: Option<f64>, end_from: f64, dt: f64, o: &mut [f64]) {
        let clear = self.clear();
        let time = |edge: &Option<Edge>, count: u64| -> (f64, f64) {
            if let Some(why) = missing {
                return (f64::NAN, why);
            }
            if !clear {
                return (f64::NAN, NO_CLEAR_EDGE);
            }
            match (count, edge) {
                (0, _) => (f64::NAN, NO_EDGE),
                (1, Some(e)) if e.t10.is_finite() && e.t90.is_finite() => ((e.t90 - e.t10) * dt, OK),
                (1, _) => (f64::NAN, CUT_OFF),
                _ => (f64::NAN, MANY),
            }
        };
        let (rise, rw) = time(&self.rise, self.rises);
        let (fall, fw) = time(&self.fall, self.falls);
        let (settle, sw) = if let Some(why) = missing {
            (f64::NAN, why)
        } else if !clear {
            (f64::NAN, NO_CLEAR_EDGE)
        } else if self.rises + self.falls == 0 {
            (f64::NAN, NO_EDGE)
        } else if self.rises + self.falls > 1 {
            (f64::NAN, MANY)
        } else {
            let e = self.rise.or(self.fall);
            match e {
                Some(e) if e.t10.is_finite() => {
                    // Still moving in the last tenth of the span: the end level is not known.
                    if self.last_out >= end_from { (f64::NAN, NOT_SETTLED) } else { ((self.last_out + 1.0 - e.t10) * dt, OK) }
                }
                _ => (f64::NAN, CUT_OFF),
            }
        };
        let f = if clear && self.periods > 0 { self.periods as f64 / (self.period_sum * dt) } else { f64::NAN };
        let v = [
            self.n as f64, self.mean(), self.rms(), self.min, self.max, clear as u8 as f64, self.rises as f64, self.falls as f64,
            self.periods as f64, f, self.above as f64 / self.n.max(1) as f64, self.level, rise, rw, fall, fw, settle, sw,
        ];
        for (o, v) in o.iter_mut().zip(v) {
            *o = v;
        }
    }
}

/// Current, voltage and power together.
pub struct Measure {
    pub ch: [Channel; 3],
    pub pass: u8,
    pub lost: u64,
    /// Samples in longer runs the unit did not measure.
    none: u64,
    lo: i64,
    hi: i64,
}

impl Measure {
    pub fn new(levels: [f64; 3], lo: i64, hi: i64) -> Measure {
        Measure { ch: levels.map(Channel::new), pass: 1, lost: 0, none: 0, lo, hi }
    }

    fn end_from(&self) -> f64 {
        self.hi as f64 - 0.1 * (self.hi - self.lo) as f64
    }

    pub fn push(&mut self, k: i64, x: [f64; 3]) {
        let kf = k as f64;
        let in_end = kf >= self.end_from();
        for (c, x) in self.ch.iter_mut().zip(x) {
            match self.pass {
                1 => c.first(x),
                2 => c.second(kf, x, in_end),
                _ => c.third(kf, x),
            }
        }
    }

    pub fn gap(&mut self, lost: u64) {
        if self.pass == 1 {
            self.lost += lost;
        }
        for c in &mut self.ch {
            c.gap();
        }
    }

    /// A sample of a longer run the unit did not measure, after its `gap`.
    pub fn blind(&mut self) {
        self.none += (self.pass == 1) as u64;
    }

    /// Why no time is given: something is missing in the span.
    fn missing(&self) -> Option<f64> {
        if self.lost > 0 { Some(LOST) } else { (self.none > 0).then_some(NOT_MEASURED) }
    }

    /// Ends a pass. True: feed the same samples once more. `quanta`: converter step of each channel.
    pub fn next(&mut self, quanta: [f64; 3]) -> bool {
        self.pass += 1;
        match self.pass {
            2 => {
                for (c, q) in self.ch.iter_mut().zip(quanta) {
                    c.quantum = q;
                    c.plan_second();
                }
                self.ch[0].n > 0
            }
            3 => {
                let mut any = false;
                if self.missing().is_none() {
                    for c in &mut self.ch {
                        any |= c.plan_third();
                    }
                }
                any
            }
            _ => false,
        }
    }

    pub fn out(&self, dt: f64, o: &mut [f64]) {
        for (c, o) in self.ch.iter().zip(o.chunks_mut(OUT)) {
            c.out(self.missing(), self.end_from(), dt, o);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const DT: f64 = 1.0 / 400_000.0;

    fn run(x: &[f64], q: f64, gap_at: Option<usize>) -> Vec<f64> {
        let mut m = Measure::new([0.5, f64::NAN, f64::NAN], 0, x.len() as i64);
        loop {
            for (k, x) in x.iter().enumerate() {
                if gap_at == Some(k) { m.gap(1) } else { m.push(k as i64, [*x, *x, *x]) }
            }
            if !m.next([q; 3]) {
                break;
            }
        }
        let mut o = vec![0.0; 3 * OUT];
        m.out(DT, &mut o);
        o
    }

    #[test]
    fn square_wave() {
        // 1 kHz, 30 % high, 0 to 1, starts low
        let x: Vec<f64> = (0..4000).map(|k| if k % 400 >= 280 { 1.0 } else { 0.0 }).collect();
        let o = run(&x, 1e-3, None);
        assert!((o[1] - 0.3).abs() < 1e-12 && (o[2] - 0.3f64.sqrt()).abs() < 1e-12);
        assert_eq!((o[5], o[6], o[7], o[8]), (1.0, 10.0, 9.0, 9.0));
        assert!((o[9] - 1000.0).abs() < 1e-6 && (o[10] - 0.3).abs() < 1e-12);
        assert_eq!((o[13], o[15], o[17]), (MANY, MANY, MANY));
        // a lost sample: one period less, no edge times
        let o = run(&x, 1e-3, Some(1000));
        assert_eq!((o[8], o[13]), (8.0, LOST));
        assert!((o[9] - 1000.0).abs() < 1e-6);
    }

    #[test]
    fn ramp_edge_and_settling() {
        // 1 V low, 100 samples of ramp, 3 V: 10 % to 90 % is 80 samples; within 1 % after 99
        let x: Vec<f64> = (0..10_000).map(|k| 1.0 + 2.0 * ((k as f64 - 2000.0) / 100.0).clamp(0.0, 1.0)).collect();
        let o = run(&x, 1e-3, None);
        assert_eq!((o[13], o[15], o[17]), (OK, NO_EDGE, OK));
        assert!((o[12] - 80.0 * DT).abs() < 0.5 * DT, "{}", o[12] / DT);
        assert!((o[16] - 89.0 * DT).abs() < 1.5 * DT, "{}", o[16] / DT);
        let y: Vec<f64> = x.iter().map(|x| 4.0 - x).collect();
        let o = run(&y, 1e-3, None);
        assert_eq!((o[13], o[15], o[17]), (NO_EDGE, OK, OK));
        assert!((o[14] - 80.0 * DT).abs() < 0.5 * DT);
    }

    /// One time constant: 10 % to 90 % is ln 9, within 1 % after ln 100 (from the start; from the 10 % point ln 90).
    #[test]
    fn exponential_edge() {
        let tau = 400.0;
        let x: Vec<f64> = (0..40_000).map(|k| if k < 4000 { 0.0 } else { 1.0 - (-(k as f64 - 4000.0) / tau).exp() }).collect();
        let o = run(&x, 1e-4, None);
        assert!((o[12] / DT / (tau * 9f64.ln()) - 1.0).abs() < 0.01, "{}", o[12] / DT / tau);
        assert!((o[16] / DT / (tau * 90f64.ln()) - 1.0).abs() < 0.01, "{}", o[16] / DT / tau);
    }

    #[test]
    fn noise_and_converter_steps_are_no_edges() {
        let mut s = 7u64;
        let mut rnd = || {
            s = s * 16807 % 2147483647;
            s as f64 / 2147483647.0
        };
        let noise: Vec<f64> = (0..50_000).map(|_| 4.0 + (0..8).map(|_| rnd()).sum::<f64>()).collect();
        let o = run(&noise, 1e-6, None);
        assert_eq!((o[5], o[13]), (0.0, NO_CLEAR_EDGE));
        assert!(o[9].is_nan());
        // flicker between two codes
        let flick: Vec<f64> = (0..50_000).map(|_| if rnd() > 0.5 { 1.0 } else { 0.0 }).collect();
        assert_eq!(run(&flick, 1.0, None)[5], 0.0);
        // still moving at the end
        let slow: Vec<f64> = (0..10_000).map(|k| if k < 1000 { 0.0 } else { 1.0 + 0.5 * k as f64 / 1e4 }).collect();
        assert_eq!(run(&slow, 1e-4, None)[17], NOT_SETTLED);
    }
}
