//! The load alone: the current of the capacitors on OUT+ taken off LOW and MID while the set voltage stands still. Off until asked for.
//!
//! The shunt sits before the capacitor, so measured = load + C dV/dt. A load that comes on is fed by the capacitor first; the voltage loop
//! brings the charge back later, and what is measured is a bump that comes late and dips below zero behind the load.
//!
//! OUT+ is not taken from its readings: one reading has 0.5 mV of noise, and the ADC adds a part that follows the current reading before
//! it (`echo`), 40 V per A at 0.1 mA. C dV/dt of that part alone is 0.3 mA for a message that draws 0.15. It is taken from the
//! current: OUT+ = regulator - shunt x current, and the regulator follows OUT+ by its loop, which is known. In that OUT+ moves by 1 mV
//! where the drop over the shunt moves by 30, and its noise is 0.02 mV.
//!
//! Only the subtrahend is smoothed, never the measured current. The slope of OUT+ is that of two halves of a window around the point:
//! the widest of `HALF` that agrees with all narrower ones. With less than 50 us to each side a slope would be noise: a pulse shorter
//! than 0.1 ms comes out 0.1 ms long, its charge is right.
//!
//! Nothing is taken off near a change of range, across a hole, and while the set voltage moves (slope.rs does that, from the readings).
//! Loop fitted on one record of 12-29 at 3.3 V, 9600 baud data; checked on four others.

use crate::pair::Point;
use std::collections::VecDeque;

/// ms per point.
const T: f64 = 2.5e-3;
/// Points to each side.
const HALF: [usize; 10] = [20, 28, 40, 56, 80, 112, 160, 224, 320, 448];
/// Noise of the current of the unit's own capacitor over these, uA rms, measured with nothing going on: LOW and MID.
const NOISE: [[f64; 10]; 2] = [
    [10.8, 7.1, 4.35, 2.64, 1.56, 0.98, 0.63, 0.42, 0.27, 0.155],
    [6.0, 3.6, 2.0, 1.06, 0.49, 0.242, 0.128, 0.064, 0.032, 0.017],
];
/// Windows agree within this many times their noise. The first is not reached by noise in a minute: beyond it OUT+ moves for sure, and
/// from `NEAR` points before to as many behind such a place the second one holds, else a bit of data would come out round.
const AGREE: [f64; 2] = [6.0, 1.5];
const NEAR: u64 = 200;
/// A loop that starts anywhere is right after 1 ms.
const SETTLE: u64 = 400;
/// The wave ahead of a change to LOW (lift.rs).
const WAVE: u64 = 60;
/// A pause this long is bridged with the last current.
const BRIDGE: u64 = 40;
/// The unit's own capacitor: at once, and behind 0.3 ms, in times the C it sends (slope.rs).
const FAST: f64 = 1.0092;
const LATE: (f64, f64) = (0.3, 0.0964);

/// The regulator: integral 1/ms, gain, lag ms, then a lead: zero and pole ms. Last the shunt, mV per uA. LOW shows its slow part, MID the fast one.
struct Loop([f64; 6]);
const LOOPS: [Loop; 2] = [Loop([6.023, 41.07, 0.5648, 0.0617, 0.0067, 0.202]), Loop([293.94, 6.0393, 0.0086, 0.002, 0.0076, 0.00202])];

/// What the ADC adds to a reading of OUT+ after a reading of `ua` in LOW, mV: measured at 3.3 V on steps with nothing connected, and
/// again with loads. Not known at other voltages.
const ECHO: [(f64, f64); 27] = [
    (-50., 0.70), (-40., 0.52), (-20., 0.26), (0., 0.), (20., 0.30), (40., 0.76), (60., 1.13), (80., 1.44), (90., 1.8), (100., 2.33), (120., 3.21), (140., 3.92), (160., 4.62), (180., 5.18),
    (200., 5.56), (220., 5.95), (240., 6.10), (260., 6.12), (280., 6.08), (300., 5.88), (320., 5.66), (340., 5.4), (360., 5.1), (380., 4.75), (400., 4.2), (420., 4.7), (440., 5.5),
];
const ECHO_AT: std::ops::Range<f64> = 3.0..3.6;

/// V to take off a reading of `v` for the slope of OUT+.
pub fn echo(ua: f64, v: f64) -> f64 {
    if !ECHO_AT.contains(&v) {
        return 0.0;
    }
    let k = ECHO.partition_point(|p| p.0 <= ua).clamp(1, ECHO.len() - 1);
    let (a, b) = (ECHO[k - 1], ECHO[k]);
    (a.1 + (b.1 - a.1) * ((ua - a.0) / (b.0 - a.0)).clamp(0.0, 1.0)) * 1e-3
}

/// A step up of the set voltage, LOW: how OUT+ goes on beside what the loop makes of the current, 1/ms by ms from the unit's mark, in times
/// the size of the step. 10 and 20 mV. From 5 steps, the same on 6 others. A step down has none: without a load the regulator runs dry in it.
#[rustfmt::skip]
const STEP_AT: [f64; 36] = [0.0, 0.05, 0.1, 0.15, 0.2, 0.25, 0.3, 0.35, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.2, 2.4, 2.7, 3.0, 3.5, 4.0, 4.5, 5.0, 6.0, 7.0, 8.0, 10.0, 12.0, 15.0, 20.0, 30.0];
#[rustfmt::skip]
const STEP: [[f64; 36]; 2] = [
    [0.0, 0.105, 0.185, 0.255, 0.310, 0.345, 0.370, 0.392, 0.402, 0.3980, 0.3820, 0.3720, 0.3620, 0.3480, 0.3380, 0.3220, 0.3040, 0.2850, 0.2640, 0.2440, 0.2240, 0.2030, 0.1750, 0.1460, 0.1100, 0.0810, 0.0560, 0.0371, 0.0170, 0.0054, -0.0005, -0.0027, -0.0033, -0.0023, -0.0007, 0.0],
    [0.0, 0.0355, 0.080, 0.130, 0.1850, 0.2380, 0.2850, 0.3170, 0.3370, 0.3600, 0.3720, 0.3740, 0.3660, 0.3540, 0.3450, 0.3310, 0.3120, 0.2930, 0.2740, 0.2530, 0.2330, 0.2116, 0.1820, 0.1530, 0.1160, 0.0850, 0.0610, 0.0410, 0.0196, 0.0060, -0.0010, -0.0032, -0.0026, -0.0012, -0.0002, 0.0],
];
/// Sizes it holds for, mV, and what the readings may be off it, in times their noise squared.
const STEP_MV: std::ops::Range<f64> = 3.0..25.0;
const STEP_FIT: f64 = 1.3;
/// Points before the mark that give the level.
const LEVEL: u64 = 800;

/// The curve and its slope for both sizes, `ms` behind the mark.
fn step_curve(ms: f64) -> [(f64, f64); 2] {
    let k = STEP_AT.partition_point(|x| *x <= ms);
    std::array::from_fn(|r| {
        let (mut sum, row) = (0.0, &STEP[r]);
        for n in 1..k.min(STEP_AT.len()) {
            sum += (STEP_AT[n] - STEP_AT[n - 1]) * (row[n] + row[n - 1]) / 2.0;
        }
        if k == 0 || k == STEP_AT.len() {
            return (sum, 0.0);
        }
        let d = ms - STEP_AT[k - 1];
        let g = row[k - 1] + (row[k] - row[k - 1]) * d / (STEP_AT[k] - STEP_AT[k - 1]);
        (sum + d * (row[k - 1] + g) / 2.0, g)
    })
}

/// A step of the set voltage that goes on, and what the readings of OUT+ say about its size.
struct Step {
    t0: u64,
    level: f64,
    noise: f64,
    /// Sums for both curves: curve squared, curve times reading; then readings squared, and their number.
    cc: [f64; 2],
    cy: [f64; 2],
    yy: f64,
    n: f64,
}

impl Step {
    /// Size, mV, and the share of the second curve.
    fn size(&self) -> Option<(f64, f64)> {
        let a: [f64; 2] = std::array::from_fn(|r| self.cy[r] / self.cc[r].max(1e-9));
        let w = ((a[0] - 10.0) / 10.0).clamp(0.0, 1.0);
        let mv = a[0] * (1.0 - w) + a[1] * w;
        let left = (0..2).map(|r| (self.yy - a[r] * self.cy[r]) / self.n.max(1.0) * [1.0 - w, w][r]).sum::<f64>();
        (self.cc[0] > 5.0 && STEP_MV.contains(&mv) && left < STEP_FIT * self.noise).then_some((mv, w))
    }
}

/// A stretch in one range without a hole.
struct Run {
    range: usize,
    from: u64,
    /// Point of the first row held.
    at: u64,
    /// Running sum of OUT+, mV, one more than there are points; and the current that comes behind 0.3 ms, uA per uF.
    sum: VecDeque<f64>,
    late: VecDeque<f64>,
    amps: f64,
    /// The loop: lead, integral, regulator, and OUT+ behind 0.3 ms.
    lead: f64,
    int: f64,
    reg: f64,
    slow: f64,
    /// The range behind it.
    then: Option<u8>,
    /// Readings of OUT+ over the loop's, mV: the newest ones, and the steps in them.
    over: VecDeque<(u64, f64)>,
    step: Option<Step>,
}

impl Run {
    fn new(p: &Point, ua: f64) -> Self {
        let drop = LOOPS[p.range as usize].0[5] * ua;
        Run { range: p.range as usize, from: p.t, at: p.t, sum: [0.0].into(), late: VecDeque::new(), amps: ua, lead: 0.0, int: drop, reg: drop, slow: 0.0, then: None, over: VecDeque::new(), step: None }
    }

    fn end(&self) -> u64 {
        self.at + self.late.len() as u64
    }

    fn step(&mut self, ua: f64) {
        let [k, p, lag, zero, pole, shunt] = LOOPS[self.range].0;
        let v = self.reg - shunt * ua;
        self.lead += T / pole * (v - self.lead);
        let x = self.lead + zero / pole * (v - self.lead);
        self.int -= T * k * x;
        self.reg += (self.int - p * x - self.reg) * (T / lag);
        let g = (v - self.slow) / LATE.0;
        self.slow += g * T;
        self.sum.push_back(self.sum.back().copied().unwrap_or(0.0) + v);
        self.late.push_back(g);
        self.amps = ua;
    }

    /// A reading of OUT+, mV, of a point that is here.
    fn read(&mut self, t: u64, mv: f64) {
        let k = (t - self.at) as usize;
        let y = mv - (self.sum[k + 1] - self.sum[k]);
        if let Some(s) = self.step.as_mut().filter(|s| t >= s.t0) {
            let ms = (t - s.t0) as f64 * T;
            if ms < STEP_AT[STEP_AT.len() - 1] {
                let (c, y) = (step_curve(ms), y - s.level);
                for r in 0..2 {
                    s.cc[r] += c[r].0 * c[r].0;
                    s.cy[r] += c[r].0 * y;
                }
                s.yy += y * y;
                s.n += 1.0;
            }
        }
        while self.over.front().is_some_and(|o| o.0 + LEVEL < t) {
            self.over.pop_front();
        }
        self.over.push_back((t, y));
    }

    /// The set voltage starts to move at `t0`.
    fn mark(&mut self, t0: u64) {
        let w = || self.over.iter().filter(|o| o.0 < t0);
        let n = w().count() as f64;
        if self.range != 0 || t0 < self.from + SETTLE || n < 100.0 {
            return;
        }
        let level = w().map(|o| o.1).sum::<f64>() / n;
        let noise = w().map(|o| (o.1 - level).powi(2)).sum::<f64>() / n;
        self.step = Some(Step { t0, level, noise, cc: [0.0; 2], cy: [0.0; 2], yy: 0.0, n: 0.0 });
    }

    /// Slope of OUT+ at `t`, V/s: at once, and as the later part sees it. Then whether a wider window did not agree within `agree`.
    fn slope(&self, t: u64, agree: f64) -> Option<(f64, f64, bool)> {
        let end = self.end() - if self.range == 1 && self.then == Some(0) { WAVE.min(self.late.len() as u64) } else { 0 };
        if t < self.from + SETTLE || t >= end {
            return None;
        }
        let (k, n) = ((t - self.at) as usize, (end - self.at) as usize);
        // The windows look back into the time the loop settles in, no further than half of it.
        let first = (self.from + SETTLE / 2).max(self.at);
        let back = (t - first) as usize;
        let (mut lo, mut hi, mut best, mut moves) = (f64::MIN, f64::MAX, None, false);
        for (&h, noise) in HALF.iter().zip(NOISE[self.range]) {
            if h > back || k + h >= n {
                break;
            }
            let s = |i: usize| self.sum[i];
            let g = ((s(k + h + 1) - s(k + 1)) - (s(k) - s(k - h))) / (h as f64 * (h + 1) as f64 * T);
            let e = agree * noise / OWN;
            if g - e > hi || g + e < lo {
                moves = true;
                break;
            }
            (lo, hi, best) = (lo.max(g - e), hi.min(g + e), Some(g));
        }
        best.map(|g| (g, self.late[k], moves))
    }
}

/// The C the noise was measured with, uF.
const OWN: f64 = 44.3;

#[derive(Default)]
pub struct Load {
    runs: VecDeque<Run>,
    /// Readings of OUT+ and a mark, until the points beside them are here.
    volts: Vec<(u64, f64)>,
    mark: Option<u64>,
    /// The newest place where OUT+ moves for sure.
    moved: u64,
}

impl Load {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    /// A reading of OUT+, V, without `echo`.
    pub fn volt(&mut self, t: u64, v: f64) {
        self.volts.push((t, v * 1e3));
    }

    /// The unit's mark: the set voltage starts to move.
    pub fn start(&mut self, t: u64) {
        self.mark = Some(t);
    }

    /// New points as measured, in order. `base`: what the unit adds to a whole frame, A: it changes from frame to frame and is no current.
    pub fn push(&mut self, pts: &[Point], base: f64) {
        for p in pts {
            if !p.ok {
                if !p.skip {
                    self.stop(None);
                }
                continue;
            }
            if p.range > 1 {
                self.stop(Some(p.range));
                continue;
            }
            let ua = (p.amps - base) * 1e6;
            let on = self.runs.back().is_some_and(|r| r.then.is_none() && r.range == p.range as usize && p.t >= r.end() && p.t - r.end() <= BRIDGE);
            if !on {
                self.stop(Some(p.range));
                self.runs.push_back(Run::new(p, ua));
            }
            if let Some(r) = self.runs.back_mut() {
                while r.end() < p.t {
                    r.step(r.amps);
                }
                r.step(ua);
            }
        }
        let Some(r) = self.runs.back_mut() else { return self.volts.clear() };
        for (t, mv) in std::mem::take(&mut self.volts) {
            if self.mark.is_some_and(|m| m <= t) {
                if let Some(m) = self.mark.take() {
                    r.mark(m);
                }
            }
            if t >= r.end() {
                self.volts.push((t, mv));
            } else if t >= r.at {
                r.read(t, mv);
            }
        }
    }

    /// The step of the set voltage at `t` is known.
    pub fn known(&self, t: u64) -> bool {
        self.stepped(t).is_some()
    }

    fn stepped(&self, t: u64) -> Option<(&Step, f64, f64)> {
        let r = self.runs.iter().find(|r| t >= r.from && t < r.end())?;
        let s = r.step.as_ref().filter(|s| t >= s.t0)?;
        s.size().map(|(mv, w)| (s, mv, w))
    }

    /// The run is over. `to`: the range behind it, none for a hole.
    fn stop(&mut self, to: Option<u8>) {
        if let Some(r) = self.runs.back_mut() {
            r.then = r.then.or(Some(to.unwrap_or(u8::MAX)));
        }
    }

    /// Take it off the points, but those that are `done`: by the point, and whether it is in a step whose size is known. `own` and `more`: the unit's capacitor and what is connected, F. Rows too old for the points after them go.
    pub fn take_off(&mut self, pts: &mut [Point], own: f64, more: f64, done: impl Fn(u64, bool) -> bool) {
        let (Some(first), Some(last)) = (pts.first().map(|p| p.t), pts.last().map(|p| p.t)) else { return };
        if self.runs.iter().all(|r| r.end() <= first || r.from > last) {
            return self.forget(last);
        }
        // Where OUT+ moves for sure, by point; a little ahead too.
        let mut sure: Vec<Option<(f64, f64, bool)>> = Vec::with_capacity((last - first) as usize + NEAR as usize + 1);
        let mut k = 0;
        for t in first..=last + NEAR {
            while self.runs.get(k).is_some_and(|r| r.end() <= t) {
                k += 1;
            }
            sure.push(self.runs.get(k).filter(|r| t >= r.from).and_then(|r| r.slope(t, AGREE[0])));
        }
        let mut next = vec![u64::MAX; sure.len()];
        let mut at = u64::MAX;
        for (k, s) in sure.iter().enumerate().rev() {
            if s.is_some_and(|s| s.2) {
                at = first + k as u64;
            }
            next[k] = at;
        }
        k = 0;
        for p in pts.iter_mut() {
            let i = (p.t - first) as usize;
            if next[i] == p.t {
                self.moved = p.t;
            }
            if !p.ok || p.range > 1 {
                continue;
            }
            let step = self.stepped(p.t).map(|(s, mv, w)| (s.t0, mv, w));
            if done(p.t, step.is_some()) {
                continue;
            }
            while self.runs.get(k).is_some_and(|r| r.end() <= p.t) {
                k += 1;
            }
            let Some(r) = self.runs.get(k).filter(|r| p.t >= r.from && r.range == p.range as usize) else { continue };
            let near = next[i] <= p.t + NEAR || self.moved > 0 && p.t <= self.moved + NEAR;
            let Some((mut g, late, _)) = (if near { r.slope(p.t, AGREE[1]) } else { sure[i] }) else { continue };
            if let Some((t0, mv, w)) = step {
                let c = step_curve((p.t - t0) as f64 * T);
                g += mv * (c[0].1 * (1.0 - w) + c[1].1 * w);
            }
            p.amps -= (own * FAST + more) * g + own * LATE.1 * late;
        }
        self.forget(last);
    }

    /// Nothing before the windows of the points after `last` stays.
    pub fn forget(&mut self, last: u64) {
        while self.runs.len() > 1 && self.runs[0].end() <= last {
            self.runs.pop_front();
        }
        if let Some(r) = self.runs.front_mut() {
            let from = (last + 1).saturating_sub(HALF[HALF.len() - 1] as u64 + NEAR);
            while r.at < from && !r.late.is_empty() {
                r.sum.pop_front();
                r.late.pop_front();
                r.at += 1;
            }
        }
    }
}
