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
//! than 0.1 ms comes out 0.1 ms long. The charge stays within 0.05 mV of OUT+ times the capacitors: 2 nC with the unit's own.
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
/// Windows agree within this many times their noise: noise does not get there in a minute. Beyond it OUT+ moves for sure, and from `NEAR`
/// points before to as many behind such a place each window counts by the share of it that is no noise, over `BLOCK` points to each side.
const SURE: f64 = 6.0;
const NEAR: u64 = 180;

/// Noise to leave out, in times its power.
const REST: f64 = 2.0;
const BLOCK: u64 = 60;
/// A loop that starts anywhere is right after 1 ms.
const SETTLE: u64 = 400;
/// The wave ahead of a change to LOW (lift.rs).
const WAVE: u64 = 60;
/// At both ends of a run OUT+ is looked for at its level, mV, over so many points: 1 ms.
const LEVEL_MV: f64 = 0.05;
const NONE_MV: f64 = 0.01;
const ENDS: u64 = 400;
/// A pause this long is bridged with the last current.
const BRIDGE: u64 = 40;
/// The unit's own capacitor: at once, and behind 0.3 ms, in times the C it sends (slope.rs).
const FAST: f64 = 1.0092;
const LATE: (f64, f64) = (0.3, 0.0964);
const LATER: usize = 40;

/// The regulator: integral 1/ms, gain, lag ms, then a lead: zero and pole ms. Last the shunt, mV per uA. LOW shows its slow part, MID the fast one.
struct Loop([f64; 6]);
const LOOPS: [Loop; 2] = [Loop([6.023, 41.07, 0.5648, 0.0617, 0.0067, 0.202]), Loop([293.94, 6.0393, 0.0086, 0.002, 0.0076, 0.00202])];

/// What the ADC adds to a reading of OUT+ after a current reading, mV, by the code of that. Here as uA in LOW, `CODE` a uA from `ZERO` on; MID without
/// a load is at -60. From steps with nothing connected: OUT+ follows from the charge, what it reads on top is this. Up to about 100 uA (10 V: 230) from the
/// steps of 5, 20 and 100 mV of one record of 12-29 at each voltage but 4 V; those of 10, 50 and 200 mV, not used here, gave the same within 0.3 mV. Higher
/// up from one to four rises a voltage; 1, 10 and 14.8 V there from their neighbours. 8 V on: on top of `lean` (lift.rs).
const ZERO: f64 = 7745.0;
const CODE: f64 = 102.02;
const ECHO_FROM: f64 = -80.0;
const ECHO_STEP: f64 = 20.0;
/// Under it nothing was measured. The lowest step starts at 1 V.
const ECHO_LEAST: f64 = 0.5;
const ECHO_V: [f64; 9] = [1.0, 2.0, 3.3, 4.0, 5.0, 8.0, 10.0, 12.0, 14.8];
#[rustfmt::skip]
const ECHO: [[f64; 33]; 9] = [
    [0.16, 0.02, -0.94, -1.12, -1.30, -0.53, 0.68, 1.36, 2.26, 3.12, 3.85, 4.36, 4.68, 5.08, 5.35, 5.53, 5.67, 5.74, 5.73, 5.61, 5.43, 5.21, 5.03, 4.96, 5.05, 5.36, 5.87, 6.53, 7.28, 8.11, 9.00, 9.94, 10.90],
    [0.81, -0.23, -0.97, -1.97, -2.79, -2.13, -0.73, -0.17, 1.04, 2.21, 3.23, 4.05, 4.68, 5.08, 5.35, 5.53, 5.67, 5.74, 5.73, 5.61, 5.43, 5.21, 5.03, 4.96, 5.05, 5.36, 5.87, 6.53, 7.28, 8.11, 9.00, 9.94, 10.90],
    [1.07, 0.86, 0.58, 0.30, 0.03, 0.37, 0.74, 0.95, 1.30, 2.22, 3.14, 3.88, 4.62, 5.18, 5.56, 5.95, 6.10, 6.12, 6.08, 5.88, 5.66, 5.40, 5.10, 4.75, 4.20, 4.70, 5.50, 5.84, 6.46, 7.14, 7.83, 8.41, 8.93],
    [0.49, 0.43, 0.29, 0.16, -0.01, -0.08, -0.22, -0.31, -0.20, 0.24, 0.92, 1.68, 2.31, 2.86, 3.34, 3.71, 3.91, 3.96, 3.92, 3.79, 3.58, 3.32, 3.08, 2.90, 2.93, 3.26, 3.80, 4.49, 5.25, 6.02, 6.76, 7.48, 8.21],
    [-0.35, -0.18, -0.12, -0.05, -0.04, -0.00, -0.07, 0.01, -0.25, 0.23, 0.38, 0.80, 1.27, 1.79, 2.33, 2.78, 3.08, 3.23, 3.28, 3.21, 3.03, 2.81, 2.67, 2.62, 2.76, 3.17, 3.79, 4.54, 5.39, 6.27, 7.17, 8.06, 8.96],
    [-0.84, -0.75, -0.68, -0.36, -0.17, -0.06, 0.03, 0.07, 0.27, 0.43, 0.47, 0.54, 0.59, 0.62, 0.63, 0.68, 0.72, 0.84, 1.01, 1.10, 1.10, 1.09, 1.17, 1.37, 1.81, 2.57, 3.66, 5.01, 6.41, 7.76, 9.07, 10.34, 11.62],
    [-1.21, -1.17, -0.56, -0.41, -0.04, -0.24, -0.11, -0.01, 0.29, 0.39, 0.48, 0.66, 0.88, 1.06, 1.18, 1.31, 1.45, 1.62, 1.80, 1.92, 1.92, 1.87, 1.89, 2.13, 2.81, 3.41, 3.84, 4.55, 5.33, 6.06, 6.70, 7.25, 7.82],
    [-1.75, -1.36, -0.63, -0.31, -0.05, 0.01, 0.02, 0.07, 0.38, 0.46, 0.61, 0.87, 1.21, 1.50, 1.69, 1.95, 2.18, 2.41, 2.59, 2.73, 2.73, 2.65, 2.60, 2.89, 3.82, 4.24, 4.02, 4.09, 4.24, 4.37, 4.32, 4.16, 4.03],
    [0.13, -0.41, -0.34, -0.34, -0.29, -0.03, 0.37, 0.58, 0.94, 1.18, 1.30, 1.43, 1.65, 1.82, 1.88, 1.95, 2.18, 2.41, 2.59, 2.73, 2.73, 2.65, 2.60, 2.89, 3.82, 4.24, 4.02, 4.09, 4.24, 4.37, 4.32, 4.16, 4.03],
];

/// V to take off a reading of `v` behind the current `code`, for the slope of OUT+.
pub fn echo(code: f64, v: f64) -> f64 {
    if v < ECHO_LEAST {
        return 0.0;
    }
    let x = (((code - ZERO) / CODE - ECHO_FROM) / ECHO_STEP).clamp(0.0, 31.999);
    let k = x as usize;
    let j = ECHO_V.partition_point(|a| *a <= v).clamp(1, ECHO_V.len() - 1) - 1;
    let u = ((v - ECHO_V[j]) / (ECHO_V[j + 1] - ECHO_V[j])).clamp(0.0, 1.0);
    let at = |r: &[f64; 33]| r[k] + (r[k + 1] - r[k]) * (x - k as f64);
    (at(&ECHO[j]) * (1.0 - u) + at(&ECHO[j + 1]) * u) * 1e-3
}

/// The same away from a step of the set voltage: as it was measured with loads, at 3.3 V up to 440 uA.
const AT_REST: [(f64, f64); 28] = [
    (-61., 0.84), (-50., 0.70), (-40., 0.52), (-20., 0.26), (0., 0.), (20., 0.30), (40., 0.76), (60., 1.13), (80., 1.44), (90., 1.8), (100., 2.33), (120., 3.21), (140., 3.92), (160., 4.62), (180., 5.18),
    (200., 5.56), (220., 5.95), (240., 6.10), (260., 6.12), (280., 6.08), (300., 5.88), (320., 5.66), (340., 5.4), (360., 5.1), (380., 4.75), (400., 4.2), (420., 4.7), (440., 5.5),
];
const REST_AT: std::ops::Range<f64> = 3.0..3.6;

pub fn echo_at_rest(code: f64, v: f64) -> f64 {
    let ua = (code - ZERO) / CODE;
    if !REST_AT.contains(&v) {
        return 0.0;
    }
    let k = AT_REST.partition_point(|p| p.0 <= ua).clamp(1, AT_REST.len() - 1);
    let (a, b) = (AT_REST[k - 1], AT_REST[k]);
    (a.1 + (b.1 - a.1) * ((ua - a.0) / (b.0 - a.0)).clamp(0.0, 1.0)) * 1e-3
}

/// A step up of the set voltage, LOW: how OUT+ goes on beside what the loop makes of the current, 1/ms by ms from the unit's mark, in times
/// the size of the step. 10 and 20 mV. From 5 steps, the same on 4 others. A step down has none: without a load the regulator runs dry in it.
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
/// From so many points before it on the lines of slope.rs would look into the step.
const AHEAD: u64 = 1200;
/// And it is over: 30 ms.
const STEP_END: u64 = 12_000;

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
    /// Running sums, one more than there are points: OUT+, mV, and its slope as the part behind 0.3 ms sees it, V/s.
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
    /// First point that is corrected, and the first one behind them. OUT+ is at its level at both: what the capacitor gave is what it took,
    /// and the charge stays that of the measured current. Before a change its refill would come behind it, where nothing is taken off.
    open: Option<u64>,
    shut: Option<u64>,
    /// Readings of OUT+ over the loop's, mV: the newest ones, and the steps in them.
    beside: VecDeque<(u64, f64)>,
    step: Option<Step>,
}

impl Run {
    fn new(p: &Point, ua: f64) -> Self {
        let drop = LOOPS[p.range as usize].0[5] * ua;
        Run { range: p.range as usize, from: p.t, at: p.t, sum: [0.0].into(), late: [0.0].into(), amps: ua, lead: 0.0, int: drop, reg: drop, slow: 0.0, then: None, open: None, shut: None, beside: VecDeque::new(), step: None }
    }

    fn end(&self) -> u64 {
        self.at + self.late.len() as u64 - 1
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
        self.late.push_back(self.late.back().copied().unwrap_or(0.0) + g);
        self.amps = ua;
        let t = self.end() - 1;
        if self.open.is_none() && t >= self.from + SETTLE && (self.off(t).abs() < NONE_MV || t >= self.from + SETTLE + ENDS) {
            self.open = Some(t);
        }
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
        while self.beside.front().is_some_and(|o| o.0 + LEVEL < t) {
            self.beside.pop_front();
        }
        self.beside.push_back((t, y));
    }

    /// The set voltage starts to move at `t0`.
    fn mark(&mut self, t0: u64) {
        let w = || self.beside.iter().filter(|o| o.0 < t0);
        let n = w().count() as f64;
        self.step = None;
        if self.range != 0 || t0 < self.from + SETTLE || n < 100.0 {
            return;
        }
        let level = w().map(|o| o.1).sum::<f64>() / n;
        let noise = w().map(|o| (o.1 - level).powi(2)).sum::<f64>() / n;
        self.step = Some(Step { t0, level, noise, cc: [0.0; 2], cy: [0.0; 2], yy: 0.0, n: 0.0 });
    }

    /// Points a slope can be given for.
    fn span(&self) -> (u64, u64) {
        (self.open.unwrap_or(u64::MAX), self.shut.unwrap_or(self.end()))
    }

    /// OUT+ at `t`, mV from its level, over 24 points.
    fn off(&self, t: u64) -> f64 {
        let k = (t + 1 - self.at) as usize;
        let n = k.min(24);
        (self.sum[k] - self.sum[k - n]) / n as f64
    }

    /// The run is over: the last point within `ENDS` with OUT+ at its level, or nearest to it.
    fn close(&mut self) {
        let wave = if self.range == 1 && self.then == Some(0) { WAVE } else { 0 };
        let last = self.end().saturating_sub(1 + wave);
        let first = last.saturating_sub(ENDS).max(self.at);
        let near = (first..=last).rev().map(|t| (t, self.off(t).abs()));
        // At its level for a while: a slope looks 50 us ahead. In the middle of data there is no such place.
        let mut still = 0;
        let calm = near.clone().find(|n| {
            still = if n.1 < LEVEL_MV { still + 1 } else { 0 };
            still > HALF[2]
        });
        let at = calm.or_else(|| near.clone().find(|n| n.1 < LEVEL_MV)).or_else(|| near.min_by(|a, b| a.1.total_cmp(&b.1)));
        self.shut = Some(at.map_or(self.at, |n| n.0));
    }

    /// Slope of OUT+ over `h` points to each side of `t`, V/s. Near an end of the run the last window that fits counts on to it.
    fn over(&self, t: u64, h: usize) -> Option<f64> {
        // The windows look back into the time the loop settles in, no further than half of it.
        let first = (self.from + SETTLE / 2).max(self.at);
        let last = self.end() - if self.range == 1 && self.then == Some(0) { WAVE.min(self.end() - self.at) } else { 0 };
        let (lo, hi) = (first + h as u64, last.saturating_sub(h as u64 + 2));
        if lo > hi || t < first || t >= last {
            return None;
        }
        let t = t.clamp(lo, hi);
        let k = (t - self.at) as usize;
        // In one piece since `take_off`.
        let s = &self.sum.as_slices().0[k - h..k + h + 2];
        Some(((s[2 * h + 1] - s[h + 1]) - (s[h] - s[0])) / (h as f64 * (h + 1) as f64 * T))
    }

    /// The slope as the later part of the capacitor sees it, over `LATER` points to each side: one point has 1.6 uA of noise.
    fn later(&self, t: u64) -> f64 {
        let k = (t - self.at) as usize;
        let h = LATER.min(k).min(self.late.len() - 2 - k);
        (self.late[k + h + 1] - self.late[k - h]) / (2 * h + 1) as f64
    }

    /// Slope at `t`, and whether a wider window did not agree within `SURE` times the noise.
    fn slope(&self, t: u64) -> Option<(f64, bool)> {
        let (mut lo, mut hi, mut best) = (f64::MIN, f64::MAX, None);
        for (&h, noise) in HALF.iter().zip(NOISE[self.range]) {
            let Some(g) = self.over(t, h) else { break };
            let e = SURE * noise / OWN;
            if g - e > hi || g + e < lo {
                return best.map(|g| (g, true));
            }
            (lo, hi, best) = (lo.max(g - e), hi.min(g + e), Some(g));
        }
        best.map(|g| (g, false))
    }

    /// Slopes of points `a` to `b` where OUT+ moves for sure: the widest window, and what each narrower one adds in the share that is no noise.
    fn fine(&self, a: u64, b: u64) -> Vec<Option<f64>> {
        let (lo, hi) = (a.saturating_sub(BLOCK), b + BLOCK);
        let n = (hi - lo + 1) as usize;
        let mut wide: Vec<Option<f64>> = vec![None; n];
        let mut out = wide.clone();
        for j in (0..HALF.len()).rev() {
            let now: Vec<Option<f64>> = (lo..=hi).map(|t| self.over(t, HALF[j])).collect();
            let quiet = NOISE[self.range][j].powi(2) - NOISE[self.range].get(j + 1).map_or(0.0, |x| x.powi(2));
            let mut sum = Vec::with_capacity(n + 1);
            sum.push((0.0, 0u32));
            for (x, w) in now.iter().zip(&wide) {
                let (s, m) = sum[sum.len() - 1];
                sum.push(x.zip(*w).map_or((s, m), |(x, w)| (s + (x - w) * (x - w), m + 1)));
            }
            let r = BLOCK as usize;
            for k in r..n - r {
                out[k] = match (now[k], wide[k], out[k]) {
                    (Some(x), Some(w), Some(o)) => {
                        let (p, q) = (sum[k - r], sum[k + r + 1]);
                        let power = (q.0 - p.0) / (q.1 - p.1).max(1) as f64 * OWN * OWN;
                        Some(o + (x - w) * (1.0 - REST * quiet / power.max(1e-12)).max(0.0))
                    }
                    (Some(x), None, _) => Some(x),
                    (_, _, o) => o,
                };
            }
            wide = now;
        }
        out[BLOCK as usize..n - BLOCK as usize].to_vec()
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
        let newest = pts.last().map_or(0, |p| p.t);
        for (t, mv) in std::mem::take(&mut self.volts) {
            let mark = self.mark.filter(|m| *m <= t);
            if mark.is_some() {
                self.mark = None;
            }
            let end = self.runs.back().map_or(u64::MAX, |r| r.end());
            // A run goes on over a pause of `BRIDGE` points: readings older than that are beside no point any more, as in HIGH.
            let old = t + BRIDGE < newest;
            match self.runs.iter_mut().rev().find(|r| t >= r.at && t < r.end()) {
                Some(r) => {
                    if let Some(m) = mark {
                        r.mark(m);
                    }
                    r.read(t, mv);
                }
                // The point of it comes with the next frame.
                None if t >= end && !old => {
                    self.volts.push((t, mv));
                    self.mark = self.mark.or(mark);
                }
                None => {}
            }
        }
    }

    /// The step of the set voltage at `t` is known.
    pub fn known(&self, t: u64) -> bool {
        self.stepped(t).is_some()
    }

    fn stepped(&self, t: u64) -> Option<(&Step, f64, f64)> {
        let r = self.runs.iter().find(|r| t >= r.from && t < r.end())?;
        let s = r.step.as_ref().filter(|s| t + AHEAD >= s.t0 && t < s.t0 + STEP_END)?;
        s.size().map(|(mv, w)| (s, mv, w))
    }

    /// The run is over. `to`: the range behind it, none for a hole.
    fn stop(&mut self, to: Option<u8>) {
        if let Some(r) = self.runs.back_mut() {
            if r.then.is_none() {
                r.then = Some(to.unwrap_or(u8::MAX));
                r.close();
            }
        }
    }

    /// Take it off the points, but those that are `done`: by the point, and whether it is in a step whose size is known. `own` and `more`: the unit's capacitor and what is connected, F. Rows too old for the points after them go.
    pub fn take_off(&mut self, pts: &mut [Point], own: f64, more: f64, done: impl Fn(u64, bool) -> bool) {
        let (Some(first), Some(last)) = (pts.first().map(|p| p.t), pts.last().map(|p| p.t)) else { return };
        if self.runs.iter().all(|r| r.end() <= first || r.from > last) {
            return self.forget(last);
        }
        for r in &mut self.runs {
            r.sum.make_contiguous();
        }
        // Where OUT+ moves for sure, by point; a little ahead too.
        let mut plain: Vec<Option<(f64, bool)>> = Vec::with_capacity((last - first + NEAR) as usize + 1);
        let mut k = 0;
        for t in first..=last + NEAR {
            while self.runs.get(k).is_some_and(|r| r.end() <= t) {
                k += 1;
            }
            plain.push(self.runs.get(k).filter(|r| t >= r.span().0 && t < r.span().1).and_then(|r| r.slope(t)));
        }
        let mut slope: Vec<Option<f64>> = plain.iter().map(|s| s.map(|s| s.0)).collect();
        let sure = |k: usize| first + k as u64;
        let mut at = (self.moved > 0 && self.moved + NEAR >= first).then_some((first, self.moved + NEAR));
        let mut parts = vec![];
        for t in (0..plain.len()).filter(|&k| plain[k].is_some_and(|s| s.1)).map(sure) {
            if t <= last {
                self.moved = t;
            }
            match &mut at {
                Some(a) if t.saturating_sub(NEAR) <= a.1 => a.1 = t + NEAR,
                _ => parts.extend(at.replace((t.saturating_sub(NEAR).max(first), t + NEAR))),
            }
        }
        parts.extend(at);
        for (a, b) in parts.into_iter().map(|p| (p.0, p.1.min(last))).filter(|p| p.0 <= p.1) {
            for r in self.runs.iter().filter(|r| r.end() > a && r.from <= b) {
                let (a, b) = (a.max(r.span().0), b.min(r.span().1.saturating_sub(1)));
                if a <= b {
                    for (k, g) in r.fine(a, b).into_iter().enumerate() {
                        slope[(a - first) as usize + k] = g;
                    }
                }
            }
        }
        k = 0;
        for p in pts.iter_mut().filter(|p| p.ok && p.range < 2) {
            let step = self.stepped(p.t).map(|(s, mv, w)| (s.t0, mv, w));
            if done(p.t, step.is_some()) {
                continue;
            }
            while self.runs.get(k).is_some_and(|r| r.end() <= p.t) {
                k += 1;
            }
            let Some(r) = self.runs.get(k).filter(|r| p.t >= r.from && r.range == p.range as usize) else { continue };
            let Some(mut g) = slope[(p.t - first) as usize] else { continue };
            let mut late = r.later(p.t);
            if let Some((t0, mv, w)) = step {
                // The later part sees the curve as it was 0.3 ms ago.
                // Over 50 us to each side, as the slope itself.
                let y = |ms: f64| { let c = step_curve(ms.max(0.0)); mv * (c[0].0 * (1.0 - w) + c[1].0 * w) };
                let d = HALF[0] as f64 * T;
                let at = |ms: f64| (y(ms + d) - y(ms - d)) / (2.0 * d);
                let ms = (p.t as f64 - t0 as f64) * T;
                (g, late) = (g + at(ms), late + at(ms - LATE.0));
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
            while r.at < from && r.late.len() > 1 {
                r.sum.pop_front();
                r.late.pop_front();
                r.at += 1;
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// What the shunt sees of a load in uA by ms: capacitor and loop in steps of 0.125 us, with the noise the unit has at these windows.
    fn measured(range: u8, n: u64, load: impl Fn(f64) -> f64, more: f64) -> Vec<Point> {
        let [k, p, lag, zero, pole, shunt] = LOOPS[range as usize].0;
        let (mut v, mut lead, mut int, mut reg, mut slow, mut r) = (0.0f64, 0.0, 0.0, 0.0, 0.0, 88172645463325252u64);
        let (c, h) = (44.0, T / 20.0);
        (0..n).map(|t| {
            for _ in 0..20 {
                let i = (reg - v) / shunt - load(t as f64 * T);
                let g = (v - slow) / LATE.0;
                slow += h * g;
                v += h * (i - c * LATE.1 * g) / (c * FAST + more);
                lead += h / pole * (v - lead);
                let x = lead + zero / pole * (v - lead);
                int -= h * k * x;
                reg += h / lag * (int - p * x - reg);
            }
            let mut z = 0.0;
            for _ in 0..12 {
                r ^= r << 13;
                r ^= r >> 7;
                r ^= r << 17;
                z += (r >> 11) as f64 / (1u64 << 53) as f64;
            }
            let ua = (reg - v) / shunt + (z - 6.0) * [0.17, 11.0][range as usize];
            Point { t, amps: ua * 1e-6, volts: 3.3, range, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 }
        }).collect()
    }

    /// Frame by frame as in the stream, one frame behind.
    fn alone(pts: &[Point], more: f64) -> Vec<f64> {
        let (mut l, mut out, mut held) = (Load::default(), Vec::new(), Vec::<Point>::new());
        for f in pts.chunks(819).chain([&[][..]]) {
            l.push(f, 0.0);
            l.take_off(&mut held, 44e-6, more * 1e-6, |_, _| false);
            out.extend(held.iter().map(|p| p.amps * 1e6));
            held = f.to_vec();
        }
        out
    }

    fn ends(v: &[f64]) -> (f64, f64) {
        v.iter().fold((f64::MAX, f64::MIN), |q, x| (q.0.min(*x), q.1.max(*x)))
    }

    #[test]
    fn a_pulse_comes_back_whole_and_nothing_behind_it() {
        for more in [0.0, 100.0] {
            let p = measured(0, 40_000, |ms| if (50.0..51.0).contains(&ms) { 150.0 } else { 0.0 }, more);
            let o = alone(&p, more);
            let m: Vec<f64> = p.iter().map(|p| p.amps * 1e6).collect();
            assert!(ends(&m).0 < -10.0, "the dip is there: {:?}", ends(&m));
            let on = ends(&o[20_060..20_340]);
            let noise = 25.0 * (1.0 + more / 44.0);
            assert!(on.0 > 150.0 - noise && on.1 < 150.0 + noise, "{more}: {on:?}");
            let after = ends(&o[20_460..30_000]);
            assert!(after.0 > -noise && after.1 < noise, "{more}: {after:?}");
            // Within 0.05 mV of OUT+.
            let q = |v: &[f64]| v.iter().sum::<f64>() * T;
            assert!((q(&o) - 150.0).abs() < 0.05 * (44.0 + more), "{more}: {} nC, measured {}", q(&o), q(&m));
            assert!((q(&o) - q(&m)).abs() < 0.05 * (44.0 + more), "{more}: {} and {}", q(&o), q(&m));
        }
    }

    #[test]
    fn at_rest_it_adds_no_noise() {
        for (range, most) in [(0, 1.5), (1, 1.0)] {
            let p = measured(range, 80_000, |_| 0.0, 0.0);
            let e = ends(&p.iter().zip(alone(&p, 0.0)).map(|(p, o)| o - p.amps * 1e6).collect::<Vec<_>>());
            assert!(e.0 > -most && e.1 < most, "{range}: {e:?}");
        }
    }

    /// The load comes on just ahead of the change to MID: its refill comes behind it, so nothing is taken off here.
    #[test]
    fn ahead_of_a_change_the_charge_stays() {
        let mut p = measured(0, 20_000, |ms| if ms > 49.7 { 900.0 } else { 0.0 }, 0.0);
        let low = p.clone();
        let mid = measured(1, 8_000, |_| 900.0, 0.0);
        p.extend(mid.into_iter().map(|q| Point { t: q.t + 20_000, ..q }));
        let o = alone(&p, 0.0);
        for t in 19_890..20_400 {
            assert_eq!(o[t], p[t].amps * 1e6, "{t}");
        }
        let d: f64 = low.iter().zip(&o).map(|(p, o)| o - p.amps * 1e6).sum::<f64>() * T;
        assert!(d.abs() < 3.0, "{d} nC");
    }

    #[test]
    fn a_hole_starts_again() {
        let mut p = measured(0, 20_000, |_| 20.0, 0.0);
        for q in &mut p[10_000..10_100] {
            (q.ok, q.amps) = (false, 0.0);
        }
        let o = alone(&p, 0.0);
        assert!((10_000..10_500).all(|t| o[t] == p[t].amps * 1e6));
        assert!(ends(&o[10_100..]).0 > 15.0);
    }

    /// Half a second in HIGH: this looks at LOW and MID only, so nothing of OUT+ is kept for later. It was, and the page stood still after minutes.
    #[test]
    fn nothing_piles_up_in_high() {
        let mut l = Load::default();
        let pt = |t: u64, range: u8| Point { t, amps: 0.1, volts: 3.3, range, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 };
        for f in 0..200u64 {
            let p: Vec<Point> = (f * 1024..(f + 1) * 1024).map(|t| pt(t, if f < 3 { 0 } else { 2 })).collect();
            p.iter().step_by(2).for_each(|p| l.volt(p.t, 3.3));
            l.push(&p, 0.0);
            assert!(l.volts.len() <= 2048, "frame {f}: {} readings wait", l.volts.len());
        }
    }

    #[test]
    fn the_echo_goes_by_the_code() {
        assert!(echo(ZERO, 3.3).abs() < 0.05e-3);
        assert_eq!(echo(ZERO + 160.0 * CODE, 0.3), 0.0);
        assert!((echo(ZERO + 160.0 * CODE, 3.3) - 4.62e-3).abs() < 1e-9);
        assert!((echo(ZERO + 160.0 * CODE, 4.0) - 2.31e-3).abs() < 1e-9);
        assert_eq!(echo_at_rest(ZERO + 160.0 * CODE, 5.0), 0.0);
    }
}
