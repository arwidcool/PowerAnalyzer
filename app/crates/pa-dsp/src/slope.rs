//! The current of the capacitor on OUT+, sample by sample: C times the slope of the measured voltage at the same moment.
//!
//! Only the subtrahend is smoothed, never the measured current (hard rule, 12-22). The voltage samples are put in bins of
//! 20 us. The slope of a bin is that of a straight line through the bins around it, over the widest window that still
//! agrees with the narrower ones: 100 us at an edge, 7.7 ms at rest.
//!
//! All of the slope counts, also at rest. OUT+ wanders by 0.5 mV, up fast and back slowly. A slope left out because it
//! looked like noise took the way up off and not the way back: 100 nA of noise in 0.1 s readings instead of 34 [V] 26.413.
//!
//! While the unit moves the output, C has three parts (`FAST`, `LATE`): one C for all left up to 2.3 mA in fast rises and 0.2 mA
//! in falls.
//!
//! No line goes across a change of range, but one into MID without a load, or into MID or HIGH while the unit marks a move. OUT+ jumps there by up to 6 mV in the slots the unit blanks, so no sample saw that
//! charge: a line across it took up to 5.5 mA off samples that read 0.

use crate::pair::Point;
use std::collections::VecDeque;

const BIN: u64 = 8;
/// Bins to each side. Ahead no more than one frame, the one that waits: the same line for every point at rest.
const HALF: [usize; 8] = [2, 4, 8, 16, 32, 64, 128, 256];
const AHEAD: usize = 128;
/// Windows agree within this many times their own noise. At 4 the noise at rest ended the window early [V] 26.413.
const AGREE: f64 = 6.0;
/// The noise is that of the bins held, 10 ms: 7 % off from one frame to the next, 17 % too low once in 100 s. A chance run of
/// 5 times the noise then counted as 6 and drew 56 uA for 20 us at rest. So a bin that ends its window early alone
/// in its frame must do so with the mean noise of the last 0.26 s too. When OUT+ really moves, more bins do. Not near a change
/// of range.
const NOISE_N: u32 = 128;
/// In a step of the set voltage: the shortest window by its place in `HALF`, and how far windows may be apart in times their noise. For MID and
/// HIGH, for LOW, and for LOW from `ECHO_UA` on, where what the ADC adds to OUT+ is not smooth (load.rs).
const STEP: [(usize, f64); 3] = [(2, 3.5), (4, 5.0), (4, 5.0)];
const ECHO_UA: f64 = 300e-6;
/// A cube over less than this, V, is loose behind its first 0.46 ms: at its end it drew 35 uA in a fall of 20 mV.
const CUBE_LEAST: f64 = 5e-3;
/// Bins of the shortest line, also at a kink.
const MIN: usize = 2 * HALF[0] + 1;
const KEEP: u64 = HALF[7] as u64;
/// The unit's C was fitted with a clock that left out the pauses of the ADC (`pause_before`) [V] 26.440.
const C_TIME: f64 = 1.056;
/// In a fall the capacitor gives back less than it took, per volt at OUT+. Fitted on 3 runs of one unit, checked on others.
const FALL_PER_V: f64 = 0.011;
/// Slope in V/s from which all of that counts.
const FALL_FULL: f64 = 1.0;

/// The part of C that counts at OUT+ of `v` volts and a slope of `g` V/s.
pub(crate) fn share(v: f64, g: f64) -> f64 {
    C_TIME * (1.0 - FALL_PER_V * v.max(0.0) * (-g / FALL_FULL).clamp(0.0, 1.0))
}

/// In a move the unit marks, all in times the C it sends. The part that follows OUT+ at once: at 0 V, and more per volt.
/// Rises and falls take the same. Fitted on 163 steps of one record, checked on 761 of four others.
const FAST: [f64; 2] = [1.0092, 0.00119];
/// Two parts that follow later: time constant in s, share at 0 V and per volt. The unit takes off the ones from 20 ms on, and
/// too much of them above 7 V: the second one gives that back. Fitted again on 16 steps of 12-27, checked on 16 others: with the
/// share before, 27 to 32 uA stood after a fall from 12 to 5 V, 10 at most now [V] 26.1090.
const LATE: [(f64, f64, f64); 2] = [(0.3e-3, 0.0964, 0.0), (10e-3, 0.0106, -0.00157)];
/// The second one after a fall: share at 0 V and per volt.
const LATE_FALL: (f64, f64) = (-0.0064, 0.00043);
/// A rise: at once at 0 V, more per volt of OUT+, less per volt it started from; then the two later parts, the second one more
/// per volt. Fitted on 21 steps of 12-27 17:40, 1 to 15 V, nothing connected; on 120 others what is left in MID went from 53 to
/// 43 and from 74 to 49 uA, means of 0.2 ms [V] 26.1239.
const RISE: [f64; 3] = [1.00663, 0.00207, -0.00092];
const RISE_LATE: [(f64, f64); 2] = [(0.0939, 0.0), (0.0028, -0.00045)];
/// Slope that says by itself which way the move goes, V/s.
const CLEAR: f64 = 20.0;
/// It counts until this long after the last marked frame, bins: 0.1 s. Behind it, and for a load that moves OUT+: `share`.
const AFTER: u64 = 5000;

/// The capacitor's current over C, V/s: slope `g`, and `l` as the later parts see it.
fn in_move(v: f64, g: f64, l: &[f64; 2], from: f64) -> f64 {
    let v = v.max(0.0);
    if if g.abs() > CLEAR { g > 0.0 } else { l[1] > 0.0 } {
        return (RISE[0] + RISE[1] * v + RISE[2] * from.max(0.0)) * g + l.iter().zip(RISE_LATE).map(|(l, r)| (r.0 + r.1 * v) * l).sum::<f64>();
    }
    let slow = if l[1] < 0.0 { LATE_FALL } else { (LATE[1].1, LATE[1].2) };
    (FAST[0] + FAST[1] * v) * g + (LATE[0].1 + LATE[0].2 * v) * l[0] + (slow.0 + slow.1 * v) * l[1]
}

/// The capacitor in a move the unit marks.
#[derive(Clone, Copy, Default)]
struct Move {
    /// First bin not counted yet, and the last one of a marked frame.
    next: u64,
    end: u64,
    /// dV/dt as the two slower parts see it, V/s.
    late: [f64; 2],
    /// Those of the last bin counted: two frames may share it.
    last: [f64; 2],
    /// OUT+ where the move started, and whether the frame before was part of one.
    from: f64,
    on: bool,
}

/// A fall from rest: the set voltage goes down in a line, the loop follows, and the current out of the capacitor grows with
/// the square of the time. OUT+ then falls with its cube, one number to fit, from the start the unit marks. Without it the
/// lines above look ahead into the fall and draw a load of up to 0.1 mA up to 2 ms before it [V] 26.1056.
const CUBE: u64 = 62;
/// The cube starts so many points before the unit's mark, 75 us: with it all of 12 falls hold, 7 to 23 uA are left [V] 26.1060.
const EARLY: u64 = 30;
/// A switch-off: the regulator stops at the mark itself, the current falls in a line and OUT+ with the square of the time. So many
/// bins of it: LOW reads 30 us of them, later the voltage goes its own way [V] 26.1063.
const SQUARE: u64 = 15;
/// Bins before the start that say where OUT+ was and how it drifted; at least so many.
const REST: usize = 150;
const REST_MIN: usize = 40;
/// The cube holds when what it leaves is no more than this times the noise before the start, plus so much, V.
const HOLDS: (f64, f64) = (1.5, 0.2e-3);

/// A rise out of LOW that the unit times (lowmid.rs has its first 0.15 ms): from `UP_FROM` points behind the change into MID on,
/// OUT+ goes up with the square and the cube of the time, over `UP_BINS` at most and `UP_LEAST` at least. 69 rises: 0.5 to 2 ms
/// behind the change 336 uA were left with the lines above, 40 to 50 with this [V] 26.1072.
const UP_FROM: u64 = 80;
const UP_BINS: usize = 150;
const UP_LEAST: usize = 60;
/// The end of the fit is not used: a curve is loose there.
const UP_END: usize = 20;

#[derive(Clone, Copy)]
struct Rise {
    /// Where it starts to bend, and the first point behind its use.
    t0: u64,
    to: u64,
    drift: f64,
    grow: [f64; 2],
}

impl Rise {
    fn at(&self, t: u64) -> Option<f64> {
        let x = t.saturating_sub(self.t0) as f64;
        (t >= self.t0 - UP_FROM && t < self.to).then(|| self.drift + 2.0 * self.grow[0] * x + 3.0 * self.grow[1] * x * x)
    }
}

#[derive(Clone, Copy)]
struct Fall {
    t0: u64,
    /// V per point before it, V per point^3 after it.
    drift: f64,
    grow: f64,
    off: bool,
}

fn span(off: bool) -> u64 {
    if off { SQUARE } else { CUBE }
}

impl Fall {
    fn at(&self, t: u64) -> Option<f64> {
        let Some(x) = t.checked_sub(self.t0) else {
            return (t / BIN == self.t0 / BIN).then_some(self.drift);
        };
        let x = (x < span(self.off) * BIN).then_some(x as f64)?;
        Some(self.drift + if self.off { 2.0 * self.grow * x } else { 3.0 * self.grow * x * x })
    }
}

/// Slope in V a bin, its noise, and whether the window lies the same to both sides.
type Line = (f64, f64, bool);

#[derive(Default)]
pub struct Slope {
    /// Point where the unit starts to move the set voltage.
    start: Option<u64>,
    /// That start is a switch-off.
    off: bool,
    /// The change into MID of a rise that the unit times.
    rise: Option<u64>,
    /// Number of the first bin, then sum and count of each.
    at: u64,
    bins: VecDeque<(f64, u32)>,
    /// OUT+ has a kink at both ends of this time: no line goes through it.
    kink: Option<(u64, u64)>,
    /// Changes of range: bins of the last value before and the first one after, and whether it is to a coarser one.
    cuts: Vec<(u64, u64, bool)>,
    /// Changes to a coarser range: point of the last value before. They end the line only for the samples up to it.
    walls: Vec<u64>,
    /// Mean noise of one voltage sample since the last marked move, and its number of frames.
    level: (f64, u32),
    /// The move going on, or just over.
    own: Option<Move>,
    /// `take_off_step` is asked for.
    step: bool,
    /// Of each bin asked for: its place in `STEP`.
    low: Vec<u8>,
    /// Changes to a coarser range from a high current in LOW: bin of the first current behind it.
    ups: Vec<u64>,
    /// The same from a low current: point of the last one in LOW. LOW's drop goes into the capacitor behind it.
    ends: Vec<u64>,
}

impl Slope {
    pub fn clear(&mut self) {
        self.bins.clear();
        self.kink = None;
        self.start = None;
        self.rise = None;
        self.cuts.clear();
        self.ups.clear();
        self.ends.clear();
        self.walls.clear();
        self.own = None;
        self.level = (0.0, 0);
    }

    pub fn kink(&mut self, from: u64, to: u64) {
        self.kink = Some((from / BIN, (to / BIN).max(from / BIN)));
    }

    /// A change of range between these two points.
    /// The unit's mark: the set voltage starts to move at `t`, or the output goes off.
    pub fn start(&mut self, t: u64, off: bool) {
        self.start = Some(t.saturating_sub(if off { 0 } else { EARLY }));
        self.off = off;
    }

    /// The fall behind the marked start, when OUT+ shows one from rest. Only OUT+ decides, never the current.
    fn fall(&self) -> Option<Fall> {
        let t0 = self.start?;
        let b = t0 / BIN;
        let n = b.checked_sub(self.at)? as usize;
        let to = n + span(self.off) as usize;
        let power = if self.off { 2 } else { 3 };
        if n < REST_MIN || self.bins.len() < to {
            return None;
        }
        let from = n.saturating_sub(REST);
        // Least squares over 1, x and the cube, or the square, from the start on. x in ms, so the sums stay small.
        let ms = |k: usize| ((self.at + k as u64) as f64 * BIN as f64 + (BIN - 1) as f64 / 2.0 - t0 as f64) / 400.0;
        let v0 = self.bins.range(from..to).find(|b| b.1 > 0).map(|b| b.0 / b.1 as f64)?;
        let (mut m, mut r) = ([[0.0f64; 3]; 3], [0.0f64; 3]);
        let rows = || (from..to).filter(|&k| self.bins[k].1 > 0).map(|k| {
            let x = ms(k);
            ([1.0, x, x.max(0.0).powi(power)], self.bins[k].0 / self.bins[k].1 as f64 - v0, self.bins[k].1 as f64, x)
        });
        for (a, y, w, _) in rows() {
            for i in 0..3 {
                r[i] += w * a[i] * y;
                for j in 0..3 {
                    m[i][j] += w * a[i] * a[j];
                }
            }
        }
        let c = solve(m, r)?;
        let left = |after: bool| {
            let (s, n) = rows().filter(|q| (q.3 > 0.0) == after).fold((0.0, 0.0), |(s, n), (a, y, w, _)| {
                let e = y - a[0] * c[0] - a[1] * c[1] - a[2] * c[2];
                (s + w * e * e, n + 1.0)
            });
            (s / f64::max(n, 1.0)).sqrt()
        };
        (c[2] < 0.0 && left(true) < HOLDS.0 * left(false) + HOLDS.1).then(|| Fall { t0, drift: c[1] / 400.0, grow: c[2] / 400f64.powi(power), off: self.off })
    }

    /// A rise took MID at `t`.
    pub fn rise(&mut self, t: u64) {
        self.rise = Some(t);
    }

    /// The curve behind it, from what is here of OUT+. Only OUT+ decides, never the current.
    fn climb(&self) -> Option<Rise> {
        let change = self.rise?;
        let t0 = change + UP_FROM;
        let n = (change / BIN).checked_sub(self.at)? as usize;
        let to = (((t0 / BIN - self.at) as usize) + UP_BINS).min(self.bins.len());
        if n < REST_MIN || to < (t0 / BIN - self.at) as usize + UP_LEAST {
            return None;
        }
        let from = n.saturating_sub(REST);
        let ms = |k: usize| ((self.at + k as u64) as f64 * BIN as f64 + (BIN - 1) as f64 / 2.0 - t0 as f64) / 400.0;
        let v0 = self.bins.range(from..to).find(|b| b.1 > 0).map(|b| b.0 / b.1 as f64)?;
        let rows = || (from..to).filter(|&k| self.bins[k].1 > 0).map(|k| {
            let (x, z) = (ms(k), ms(k).max(0.0));
            ([1.0, x, z * z, z * z * z], self.bins[k].0 / self.bins[k].1 as f64 - v0, self.bins[k].1 as f64, x)
        });
        let c = least(rows().map(|r| (r.0, r.1, r.2)))?;
        let left = |after: bool| {
            let (s, n) = rows().filter(|q| (q.3 > 0.0) == after).fold((0.0, 0.0), |(s, n), (a, y, w, _)| {
                let e = y - a.iter().zip(&c).map(|(a, c)| a * c).sum::<f64>();
                (s + w * e * e, n + 1.0)
            });
            (s / f64::max(n, 1.0)).sqrt()
        };
        let end = (self.at + (to - UP_END) as u64) * BIN;
        (left(true) < HOLDS.0 * left(false) + HOLDS.1).then(|| Rise { t0, to: end, drift: c[1] / 400.0, grow: [c[2] / 400f64.powi(2), c[3] / 400f64.powi(3)] })
    }

    /// The end of the square behind a switch-off.
    pub fn square_end(&self) -> Option<u64> {
        self.start.filter(|_| self.off).map(|t| t + SQUARE * BIN)
    }

    /// From point `t` on the current is no longer read at the upper end of LOW: what the ADC adds to OUT+ is another.
    pub fn up(&mut self, t: u64) {
        self.ups.push(t / BIN);
    }

    pub fn cut(&mut self, from: u64, to: u64, coarser: bool) {
        self.cuts.push((from / BIN, to / BIN, coarser));
    }

    /// The changes to a coarser range with a load: the drop over the shunt that goes out of the path charges the capacitor after it.
    /// A line across it took that charge off samples from before it: 0.4 mA read -9.5 mA.
    pub fn walls(&mut self, from: Vec<u64>) {
        self.walls = from;
    }

    /// A valid voltage sample at point `t`.
    pub fn volt(&mut self, t: u64, v: f64) {
        let b = t / BIN;
        if self.bins.is_empty() {
            self.at = b;
        }
        if b < self.at {
            return;
        }
        while self.at + self.bins.len() as u64 <= b {
            self.bins.push_back((0.0, 0));
        }
        let k = (b - self.at) as usize;
        self.bins[k].0 += v;
        self.bins[k].1 += 1;
    }

    /// OUT+ before point `t`, and how far it has moved since, V: 2 ms before it against the newest 0.5 ms.
    pub fn moved(&self, t: u64) -> Option<(f64, f64)> {
        let k = (t / BIN).checked_sub(self.at)? as usize;
        let level = |a: usize, b: usize| {
            let (s, n) = self.bins.range(a.min(b)..b).fold((0.0, 0), |q, b| (q.0 + b.0, q.1 + b.1));
            (n > 0).then(|| s / n as f64)
        };
        let n = self.bins.len();
        if n < k + 25 {
            return None;
        }
        let was = level(k.saturating_sub(100), k)?;
        Some((was, level(n - 25, n)? - was))
    }

    /// LOW ends with point `t` at a low current: no line of a point up to it goes on behind it.
    pub fn end(&mut self, t: u64) {
        self.ends.push(t);
    }

    /// `take_off` for the points of a step of the set voltage (`STEP`): this one holds readings of OUT+ without what the ADC adds.
    pub fn take_off_step(&mut self, pts: &mut [Point], cap: f64, moving: bool, done: impl Fn(u64) -> bool) {
        self.step = true;
        self.take_off(pts, cap, moving, done);
    }

    /// Take the capacitor's current off the points, but those that are `done`: all of it is off there already. Bins too old for the points after them go.
    pub fn take_off(&mut self, pts: &mut [Point], cap: f64, moving: bool, done: impl Fn(u64) -> bool) {
        let (Some(first), Some(last)) = (pts.first().map(|p| p.t / BIN), pts.last().map(|p| p.t / BIN)) else { return };
        if cap > 0.0 && !self.bins.is_empty() {
            let noise = self.noises(moving);
            let (fall, climb) = (self.fall(), self.climb());
            let small = self.step && fall.is_some_and(|f| !f.off && -f.grow * ((CUBE * BIN) as f64).powi(3) < CUBE_LEAST);
            if self.step {
                self.low = vec![0; (last - first + 1) as usize];
                for p in pts.iter().filter(|p| p.range == 0) {
                    let l = &mut self.low[(p.t / BIN - first) as usize];
                    *l = (*l).max(1 + (p.amps > ECHO_UA) as u8);
                }
            }
            let bent = |t: u64| fall.filter(|f| !small || t < f.t0 + CUBE * BIN * 3 / 8).and_then(|f| f.at(t)).or_else(|| climb.and_then(|r| r.at(t)));
            if let Some(f) = fall.filter(|_| !small) {
                self.kink = Some((f.t0 / BIN, f.t0 / BIN));
            }
            let (mut s, shared) = self.slopes(first, last, moving, noise);
            let rate = crate::SPS_CHANNEL as f64;
            for (b, s) in (first..).zip(&mut s) {
                if let Some(g) = bent(b * BIN + BIN / 2) {
                    *s = g * rate;
                }
            }
            let own = self.own(first, last, moving, &s);
            let from = self.own.map_or(0.0, |m| m.from);
            for p in pts.iter_mut().filter(|p| p.ok && !done(p.t)) {
                // The bin of a change has points from both sides of it.
                let g = match bent(p.t) {
                    Some(g) => g * rate,
                    None => shared.iter().find(|w| p.t <= w.0 && p.t / BIN == w.0 / BIN).map_or(s[(p.t / BIN - first) as usize], |w| w.1),
                };
                p.amps -= cap * match own.get((p.t / BIN - first) as usize) {
                    Some(l) => in_move(p.volts, g, l, from),
                    None => share(p.volts, g) * g,
                };
            }
        }
        self.forget(last);
    }

    /// Nothing before the lines that bin `last` still needs. Also where no current is taken off: else all of it stayed.
    fn forget(&mut self, last: u64) {
        while self.at + KEEP < last + 1 && self.bins.pop_front().is_some() {
            self.at += 1;
        }
        let at = self.at;
        self.cuts.retain(|z| z.1 >= at);
        self.ups.retain(|z| *z >= at);
        self.ends.retain(|z| z / BIN >= at);
        self.start = self.start.filter(|t| t / BIN + CUBE >= at);
        self.rise = self.rise.filter(|t| t / BIN >= at);
    }

    /// No move of the output, and none just behind.
    pub fn quiet(&self) -> bool {
        self.own.is_none() && self.fall().is_none() && self.climb().is_none()
    }

    /// The points up to `t` went on as they are.
    pub fn passed(&mut self, t: u64) {
        self.forget(t / BIN);
    }

    /// No step of the set voltage up to `t`: no readings are held. The first point whose reading a line behind `t` still needs.
    pub fn rested(&mut self, t: u64) -> u64 {
        if let Some(m) = self.own.as_mut() {
            m.on = false;
        }
        self.bins.clear();
        self.at = (t / BIN + 1).saturating_sub(KEEP);
        self.forget(t / BIN);
        self.at * BIN
    }

    /// What is kept, for the test.
    #[cfg(test)]
    pub fn kept(&self) -> usize {
        self.bins.len() + self.cuts.len()
    }

    /// dV/dt as the slower parts of the capacitor see it, for bins `first` to `last` with the slopes `s`. Empty outside of a move.
    fn own(&mut self, first: u64, last: u64, moving: bool, s: &[f64]) -> Vec<[f64; 2]> {
        let start = self.bins.get(first.saturating_sub(self.at) as usize).filter(|b| b.1 > 0).map(|b| b.0 / b.1 as f64);
        if moving {
            let m = self.own.get_or_insert(Move { next: first, ..Default::default() });
            m.end = last;
            if !m.on {
                m.from = start.unwrap_or(m.from);
            }
        }
        if let Some(m) = self.own.as_mut() {
            m.on = moving;
        }
        let Some(m) = self.own.as_mut().filter(|m| first <= m.end + AFTER) else {
            self.own = None;
            return Vec::new();
        };
        let step = LATE.map(|p| 1.0 - (-(BIN as f64) / crate::SPS_CHANNEL as f64 / p.0).exp());
        for (l, k) in m.late.iter_mut().zip(step) {
            *l *= (1.0 - k).powi(first.saturating_sub(m.next).min(100_000) as i32);
        }
        let mut one = |(b, g): (u64, &f64)| {
            if b >= m.next {
                for ((l, o), k) in m.late.iter_mut().zip(&mut m.last).zip(step) {
                    let was = *l;
                    *l += k * (g - was);
                    *o = (was + *l) / 2.0;
                }
                m.next = b + 1;
            }
            m.last
        };
        (first..=last).zip(s).map(&mut one).collect()
    }

    /// Volts per second of bins `first` to `last`, and of the part of a bin up to a change to a coarser range.
    /// `moving`: the unit marks a move of the output. Changes to a coarser range do not count there.
    fn slopes(&self, first: u64, last: u64, moving: bool, noise: [f64; 2]) -> (Vec<f64>, Vec<(u64, f64)>) {
        let n = self.bins.len();
        let v0 = self.bins.iter().find(|b| b.1 > 0).map_or(0.0, |b| b.0 / b.1 as f64);
        // Running sums of w, w x, w y, w x x, w x y. x from the middle: small numbers.
        let mut c = Vec::with_capacity(n + 1);
        let mut a = [0.0f64; 5];
        c.push(a);
        for (k, b) in self.bins.iter().enumerate() {
            let (x, w) = (k as f64 - n as f64 / 2.0, b.1 as f64);
            let wy = b.0 - v0 * w;
            for (s, d) in a.iter_mut().zip([w, w * x, wy, w * x * x, x * wy]) {
                *s += d;
            }
            c.push(a);
        }
        let k = |b: u64| (b.saturating_sub(self.at) as usize).min(n);
        let kink = self.kink.filter(|z| z.1 >= self.at).map(|z| (k(z.0), k(z.1)));
        let cuts: Vec<(usize, usize, bool)> = self.cuts.iter().filter(|z| z.1 >= self.at && !(moving && z.2)).map(|z| (k(z.0), k(z.1), z.2)).collect();
        let ends = self.ends.iter().filter(|_| self.step).map(|w| k(w / BIN));
        let walls: Vec<usize> = self.walls.iter().filter(|w| !moving && *w / BIN >= self.at).map(|w| k(w / BIN)).chain(ends).collect();
        // The bins around `i` without a change of range between them. The bin of the change itself holds both sides: left out.
        let whole = |i: usize| cuts.iter().fold((0, n), |(lo, hi), &(a, b, _)| if i <= a { (lo, hi.min(a)) } else { (lo.max(b + 1).min(n), hi) });
        // Too short for a line between two changes: the slope after them, or before them when the last one is to a coarser
        // range. The drop over the shunt charges the capacitor after that one.
        let part = |i: usize| {
            let me = whole(i);
            if me.0 > 0 && me.1 < me.0 + MIN && cuts.iter().any(|c| c.2 && c.0 == me.1) {
                let p = whole(cuts.iter().filter(|c| c.1 < me.0).map(|c| c.0).max().unwrap_or(0));
                return if p.1 >= p.0 + MIN { p } else { (0, 0) };
            }
            let next = |p: &(usize, usize)| (p.1 < n).then(|| whole(p.1 + 1)).filter(|q| q.1 > p.1);
            std::iter::successors(Some(whole(i)), next).find(|p| p.1 >= p.0 + MIN).unwrap_or_else(|| whole(i))
        };
        // What was before the start of a move, up or down, never looks over it. What is after it is found as ever.
        let start = self.start.filter(|t| t / BIN >= self.at).map(|t| k(t / BIN));
        let fit = |i: usize, h: usize, before: bool, noise: f64| {
            let (mut l, mut r) = (i.saturating_sub(h), (i + h.min(AHEAD) + 1).min(n));
            match kink {
                _ if start.is_some_and(|s| i < s) => {
                    r = r.min(start.unwrap_or(n));
                    l = l.min(r.saturating_sub(MIN));
                }
                Some((a, _)) if i < a => (r, l) = (r.min(a), l.min(r.min(a).saturating_sub(MIN))),
                Some((_, b)) if i >= b => (l, r) = (l.max(b + 1).min(n), r.max(l.max(b + 1) + MIN).min(n)),
                _ => {}
            }
            let (lo, mut hi) = part(i);
            if let Some(w) = walls.iter().copied().filter(|&w| (i < w || before && i == w) && w >= lo + MIN).min() {
                hi = hi.min(w);
            }
            if l < lo || r > hi {
                (l, r) = (l.clamp(lo, hi.max(lo)), r.clamp(lo, hi.max(lo)));
                (l, r) = (l.min(r.saturating_sub(MIN)).max(lo), r.max(l + MIN).min(hi).max(lo));
            }
            let mut d = [0.0; 5];
            for (k, e) in d.iter_mut().enumerate() {
                *e = c[r][k] - c[l][k];
            }
            let sxx = d[3] - d[1] * d[1] / d[0].max(1.0);
            (sxx > 1.0).then(|| ((d[4] - d[1] * d[2] / d[0]) / sxx, noise / sxx.sqrt(), l + h == i && r == i + h + 1))
        };
        let dt = BIN as f64 / crate::SPS_CHANNEL as f64;
        // And whether a wider window did not agree.
        let slope = |b: u64, before: bool, noise: f64| {
            if b < self.at || b >= self.at + n as u64 {
                return (0.0, false);
            }
            let i = (b - self.at) as usize;
            if self.step {
                return (self.bend(&fit, i, before, noise, self.low[(b - first) as usize]) / dt, false);
            }
            let mut seen: Vec<Line> = Vec::with_capacity(HALF.len());
            let mut early = false;
            for h in HALF {
                let Some(s) = fit(i, h, before, noise) else { continue };
                // Squares: a hypot here was a third of all decoding time.
                if seen.iter().any(|u| (s.0 - u.0) * (s.0 - u.0) > AGREE * AGREE * (u.1 * u.1 + s.1 * s.1)) {
                    early = true;
                    break;
                }
                seen.push(s);
            }
            (seen.last().map_or(0.0, |s| s.0 / dt), early)
        };
        let shared = self.walls.iter().filter(|_| !moving).chain(self.ends.iter().filter(|_| self.step)).filter(|w| (first..=last).contains(&(*w / BIN))).map(|&w| (w, slope(w / BIN, true, noise[0]).0)).collect();
        let mut s: Vec<(f64, bool)> = (first..=last).map(|b| slope(b, false, noise[0])).collect();
        if noise[1] > noise[0] && self.cuts.is_empty() && self.walls.is_empty() && s.iter().filter(|s| s.1).count() == 1 {
            for (b, s) in (first..).zip(&mut s).filter(|z| z.1 .1) {
                *s = slope(b, false, noise[1]);
            }
        }
        (s.into_iter().map(|s| s.0).collect(), shared)
    }

    /// In a step of the set voltage: the slope at bin `i`, from the lines over `h` and `2 h` bins to each side. What a bend of the slope does to
    /// both cancels. The widest window that agrees with all narrower ones.
    fn bend(&self, fit: &impl Fn(usize, usize, bool, f64) -> Option<Line>, i: usize, before: bool, noise: f64, low: u8) -> f64 {
        let (least, agree) = STEP[low as usize];
        let mut seen: Vec<(f64, f64)> = Vec::with_capacity(HALF.len());
        let mut next = fit(i, HALF[least], before, noise);
        for q in least..HALF.len() {
            let Some(a) = std::mem::replace(&mut next, HALF.get(q + 1).and_then(|&h| fit(i, h, before, noise))) else { continue };
            if q < STEP[2].0 && self.ups.iter().any(|u| (self.at + i as u64).abs_diff(*u) <= 2 * HALF[q] as u64) {
                continue;
            }
            let c = match next {
                Some(b) if a.2 && b.2 => ((4.0 * a.0 - b.0) / 3.0, ((16.0 * a.1 * a.1 - 7.0 * b.1 * b.1) / 9.0).max(0.0).sqrt()),
                _ => (a.0, a.1),
            };
            if seen.iter().any(|u| (c.0 - u.0) * (c.0 - u.0) > agree * agree * (u.1 * u.1 + c.1 * c.1)) {
                break;
            }
            seen.push(c);
        }
        seen.last().map_or(0.0, |s| s.0)
    }

    /// Noise of one voltage sample: of the bins held, and the mean since the last marked move. In a move there is none: it
    /// changes with OUT+.
    fn noises(&mut self, moving: bool) -> [f64; 2] {
        let now = self.noise();
        if moving {
            self.level = (0.0, 0);
            return [now; 2];
        }
        let n = (self.level.1 + 1).min(NOISE_N);
        self.level = (self.level.0 + (now - self.level.0) / n as f64, n);
        [now, self.level.0]
    }

    /// Noise of one voltage sample, from how far each bin lies off the middle of its neighbours.
    fn noise(&self) -> f64 {
        let m = |k: usize| self.bins[k].0 / self.bins[k].1 as f64;
        let mut d: Vec<f64> = (1..self.bins.len().saturating_sub(1))
            .filter(|&k| self.bins[k - 1].1 > 0 && self.bins[k].1 > 0 && self.bins[k + 1].1 > 0)
            .map(|k| {
                let w = 1.0 / self.bins[k - 1].1 as f64 + 4.0 / self.bins[k].1 as f64 + 1.0 / self.bins[k + 1].1 as f64;
                (m(k - 1) - 2.0 * m(k) + m(k + 1)).abs() / w.sqrt()
            })
            .collect();
        if d.is_empty() {
            return 1e-3;
        }
        let h = d.len() / 2;
        // 1e-4 V: less than a step of the ADC, only against a voltage without any noise.
        (*d.select_nth_unstable_by(h, f64::total_cmp).1 / 0.6745).max(1e-4)
    }
}

/// Least squares over four numbers a row, with weights.
fn least(rows: impl Iterator<Item = ([f64; 4], f64, f64)>) -> Option<[f64; 4]> {
    let mut m = [[0.0f64; 5]; 4];
    for (a, y, w) in rows {
        for i in 0..4 {
            for j in 0..4 {
                m[i][j] += w * a[i] * a[j];
            }
            m[i][4] += w * a[i] * y;
        }
    }
    for i in 0..4 {
        let p = (i..4).max_by(|&a, &b| m[a][i].abs().total_cmp(&m[b][i].abs()))?;
        m.swap(i, p);
        if m[i][i].abs() < 1e-12 {
            return None;
        }
        let row = m[i];
        for (_, r) in m.iter_mut().enumerate().filter(|(k, _)| *k != i) {
            let f = r[i] / row[i];
            r.iter_mut().zip(&row).for_each(|(r, p)| *r -= f * p);
        }
    }
    Some(std::array::from_fn(|i| m[i][4] / m[i][i]))
}

/// Three equations, by Cramer.
fn solve(m: [[f64; 3]; 3], r: [f64; 3]) -> Option<[f64; 3]> {
    let det = |a: &[[f64; 3]; 3]| {
        a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0])
    };
    let d = det(&m);
    (d.abs() > 1e-9).then(|| {
        std::array::from_fn(|k| {
            let mut a = m;
            for i in 0..3 {
                a[i][k] = r[i];
            }
            det(&a) / d
        })
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn run(v: impl Fn(f64) -> f64, i: impl Fn(f64) -> f64, n: u64) -> Vec<f64> {
        let mut s = Slope::default();
        let mut r = 1u32;
        let mut out = Vec::new();
        let (mut held, frame) = (Vec::new(), 1024u64);
        for f in 0..n {
            let mut new = Vec::new();
            for t in f * frame..(f + 1) * frame {
                let x = t as f64 / 4e5;
                r = r.wrapping_mul(1664525).wrapping_add(1013904223);
                s.volt(t, v(x) + ((r >> 16) as f64 / 65536.0 - 0.5) * 2e-3);
                new.push(Point { t, amps: i(x), volts: 0.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
            }
            s.take_off(&mut held, 47e-6 / C_TIME, false, |_| false);
            out.extend(held.iter().map(|p: &Point| p.amps));
            held = new;
        }
        s.take_off(&mut held, 47e-6 / C_TIME, false, |_| false);
        out.extend(held.iter().map(|p| p.amps));
        out
    }

    #[test]
    fn at_rest_little_noise_comes_in() {
        let o = run(|_| 5.0, |_| 1e-6, 40);
        assert_eq!(o.len(), 40 * 1024);
        let sd = (o.iter().map(|a| (a - 1e-6) * (a - 1e-6)).sum::<f64>() / o.len() as f64).sqrt();
        assert!(sd < 0.4e-6, "{sd}");
        let mean = o.iter().sum::<f64>() / o.len() as f64;
        assert!((mean - 1e-6).abs() < 0.03e-6, "{mean}");
    }

    /// OUT+ goes up 0.5 mV in 1 ms and back in 40 ms, over and over: over 0.1 s nothing of it stays in the current.
    #[test]
    fn a_fast_way_up_and_a_slow_way_back_cancel() {
        let v = |x: f64| {
            let p = x % 0.05;
            5.0 + 0.5e-3 * if p < 1e-3 { p / 1e-3 } else { (1.0 - (p - 1e-3) / 40e-3).max(0.0) }
        };
        let i = |x: f64| {
            let p = x % 0.05;
            1e-6 + 47e-6 * if p < 1e-3 { 0.5 } else if p < 41e-3 { -0.5e-3 / 40e-3 } else { 0.0 }
        };
        let o = run(v, i, 240);
        for c in o[40_000..].chunks_exact(40_000) {
            let m = c.iter().sum::<f64>() / c.len() as f64;
            // 47 uF times the noise of the voltage put in here; the old way was 400 to 510 nA off.
            assert!((m - 1e-6).abs() < 0.06e-6, "{m}");
        }
    }

    /// A rise of 1 V at 400 V/s with a soft start and end, 2 mA of load through all of it.
    /// A fall from rest by the capacitor's own current: before its start nothing may be drawn, after it only the load.
    fn fall(mark: bool, load: f64) -> (f64, f64) {
        let (t0, frame) = (10 * 1024 + 700u64, 1024u64);
        let x = |t: u64| t.saturating_sub(t0) as f64 / 4e5;
        let (mut s, mut r, mut out, mut held) = (Slope::default(), 1u32, Vec::new(), Vec::new());
        for f in 0..14 {
            let mut new = Vec::new();
            for t in f * frame..(f + 1) * frame {
                r = r.wrapping_mul(1664525).wrapping_add(1013904223);
                s.volt(t, 11.0 - 1.5e7 * x(t).powi(3) + ((r >> 16) as f64 / 65536.0 - 0.5) * 2e-3);
                let amps = load - 47e-6 * 4.5e7 * x(t).powi(2);
                new.push(Point { t, amps, volts: 0.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
            }
            if mark && f == t0 / frame {
                s.start(t0 + EARLY, false);
            }
            s.take_off(&mut held, 47e-6 / C_TIME, false, |_| false);
            out.extend(held.iter().map(|p: &Point| p.amps - load));
            held = new;
        }
        let worst = |a: u64, b: u64| out[a as usize..b as usize].iter().fold(0.0, |w: f64, e| w.max(e.abs()));
        (worst(t0 - 1200, t0), worst(t0, t0 + 80))
    }

    #[test]
    fn a_marked_start_keeps_the_fall_out_of_what_was_before_it() {
        for load in [0.0, 150e-6] {
            let (was, _) = fall(false, load);
            let (before, after) = fall(true, load);
            assert!(was > 50e-6, "the fault is not here: {was}");
            assert!(before < 6e-6, "{before}");
            assert!(after < 15e-6, "{after}");
        }
    }

    /// A switch-off: the current falls in a line from the mark on, OUT+ with the square.
    #[test]
    fn a_switch_off_leaves_nothing_of_the_capacitor() {
        let (t0, frame) = (10 * 1024 + 300u64, 1024u64);
        let x = |t: u64| t.saturating_sub(t0) as f64 / 4e5;
        let (mut s, mut r, mut worst, mut held) = (Slope::default(), 1u32, 0.0f64, Vec::new());
        for f in 0..14 {
            let mut new = Vec::new();
            for t in f * frame..(f + 1) * frame {
                r = r.wrapping_mul(1664525).wrapping_add(1013904223);
                s.volt(t, 8.0 - 15e3 * x(t).powi(2) + ((r >> 16) as f64 / 65536.0 - 0.5) * 2e-3);
                new.push(Point { t, amps: -47e-6 * 30e3 * x(t), volts: 0.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
            }
            if f == t0 / frame {
                s.start(t0, true);
            }
            s.take_off(&mut held, 47e-6 / C_TIME, false, |_| false);
            worst = held.iter().filter(|p: &&Point| p.t > t0 - 1200 && p.t < t0 + 40).fold(worst, |w, p| w.max(p.amps.abs()));
            held = new;
        }
        assert!(worst < 25e-6, "{worst}");
    }

    #[test]
    fn a_rise_leaves_the_load() {
        let (a, w) = (400.0, 0.5e-3);
        let g = |x: f64| a * w * (1.0 + ((x - 0.02) / w).exp()).ln() - a * w * (1.0 + ((x - 0.0225) / w).exp()).ln();
        let d = |x: f64| a / (1.0 + (-(x - 0.02) / w).exp()) - a / (1.0 + (-(x - 0.0225) / w).exp());
        let o = run(|x| 5.0 + g(x), |x| 2e-3 + 47e-6 * d(x), 20);
        let worst = o.chunks(40).map(|c| (c.iter().sum::<f64>() / c.len() as f64 - 2e-3).abs()).fold(0.0, f64::max);
        assert!(worst < 0.5e-3, "{worst}: the charge alone is 18 mA");
    }

    /// OUT+ jumps 5 mV while the range changes and no sample is taken: nothing comes off the samples around it. With a real
    /// load through the change the whole of it stays, sample for sample.
    #[test]
    fn a_jump_in_a_range_change_is_not_in_the_samples() {
        for load in [0.0, 300e-6] {
            for at in [8000u64, 8003, 8007, 8180, 8195, 9210] {
                let mut s = Slope::default();
                let (mut held, mut out) = (Vec::new(), Vec::new());
                for f in 0..20u64 {
                    let mut new = Vec::new();
                    for t in f * 1024..(f + 1) * 1024 {
                        let ok = !(at..at + 4).contains(&t);
                        s.volt(t, 13.49 + if t >= at + 2 { 5e-3 } else { 0.0 });
                        if t == at + 4 {
                            s.cut(at - 1, t, false);
                        }
                        new.push(Point { t, amps: load, volts: 13.49, range: (t < at) as u8, ok, skip: !ok, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
                    }
                    s.take_off(&mut held, 47e-6, false, |_| false);
                    out.append(&mut held);
                    held = new;
                }
                s.take_off(&mut held, 47e-6, false, |_| false);
                out.append(&mut held);
                let worst = out.iter().filter(|p| p.ok).map(|p| (p.amps - load).abs()).fold(0.0, f64::max);
                assert!(worst < 1e-9, "load {load}, change at {at}: {worst}");
            }
        }
    }

    /// In a move the unit marks, a change to a coarser range changes nothing: the same bits as without one.
    #[test]
    fn a_marked_move_ignores_a_coarser_range() {
        let run = |moving: bool, change: bool| {
            let mut s = Slope::default();
            let mut p = Vec::new();
            for t in 0..2048u64 {
                s.volt(t, 5.0 + t as f64 * 1e-3 + if t >= 1000 { 25e-3 } else { 0.0 });
                p.push(Point { t, amps: 0.0, volts: 5.0, range: (t >= 1000) as u8, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
            }
            if change {
                s.walls(vec![999]);
                s.cut(999, 1100, true);
            }
            s.take_off(&mut p, 47e-6, moving, |_| false);
            p.iter().map(|p| p.amps.to_bits()).collect::<Vec<_>>()
        };
        assert!(run(true, true) == run(true, false));
        assert!(run(false, true) != run(false, false));
    }

    /// A change to a coarser range: OUT+ jumps 25 mV after it. The samples before it keep their load, also in the bin they share
    /// with the change. Fails with a line across: 0.4 mA read -9.5 mA on the unit.
    #[test]
    fn samples_before_a_coarser_range_keep_their_load() {
        for at in [8000u64, 8003, 8007, 8180, 8195, 9215] {
            let mut s = Slope::default();
            let (mut held, mut out) = (Vec::new(), Vec::new());
            for f in 0..20u64 {
                let mut new = Vec::new();
                for t in f * 1024..(f + 1) * 1024 {
                    let ok = !(at..at + 2).contains(&t);
                    s.volt(t, 5.0 + if t >= at { 25e-3 * (1.0 - (-((t - at) as f64) / 40.0).exp()) } else { 0.0 });
                    if t == at + 2 {
                        s.walls(vec![at - 1]);
                    }
                    new.push(Point { t, amps: 0.4e-3, volts: 5.0, range: (t >= at) as u8, ok, skip: !ok, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
                }
                s.take_off(&mut held, 47e-6, false, |_| false);
                out.append(&mut held);
                held = new;
            }
            let worst = out.iter().filter(|p| p.t < at).map(|p| (p.amps - 0.4e-3).abs()).fold(0.0, f64::max);
            assert!(worst < 1e-9, "change at {at}: {worst}");
        }
    }

    /// 10 us in MID between HIGH and HIGH: too short for a line. The charge after the second change is not taken off there.
    #[test]
    fn a_short_stay_before_a_coarser_range() {
        let mut s = Slope::default();
        let mut p = Vec::new();
        for t in 0..1024u64 {
            s.volt(t, 5.0 + if t >= 406 { 50e-3 - (t - 406) as f64 * 0.6e-3 } else { 0.0 });
            p.push(Point { t, amps: 40e-3, volts: 5.0, range: if (400..405).contains(&t) { 1 } else { 2 }, ok: t != 405, skip: t == 405, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        }
        s.cut(399, 400, false);
        s.walls(vec![404]);
        s.cut(404, 406, true);
        s.take_off(&mut p, 47e-6, false, |_| false);
        assert!(p[..405].iter().all(|p| (p.amps - 40e-3).abs() < 1e-6));
    }

    /// Two changes 60 us apart, OUT+ rising at 20 V/s all the time: only the rise comes off, in between too.
    #[test]
    fn two_changes_close_together() {
        let mut s = Slope::default();
        let mut p = Vec::new();
        for t in 0..1024u64 {
            let jump = [400u64, 424].iter().filter(|&&a| t >= a).count() as f64 * 3e-3;
            s.volt(t, 5.0 + 20.0 * t as f64 / 4e5 + jump);
            p.push(Point { t, amps: 47e-6 * 20.0 * C_TIME, volts: 5.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        }
        s.cut(399, 400, false);
        s.cut(423, 424, false);
        s.take_off(&mut p, 47e-6, false, |_| false);
        assert!(p.iter().all(|p| p.amps.abs() < 1e-6), "{:?}", p.iter().map(|p| p.amps.abs()).fold(0.0, f64::max));
    }

    /// The share of C falls with the voltage in a fall only, without a jump at rest.
    #[test]
    fn a_fall_gives_back_less() {
        assert_eq!(share(15.0, 100.0), C_TIME);
        assert_eq!(share(15.0, 0.0), C_TIME);
        assert!((share(10.0, -20.0) / C_TIME - 0.89).abs() < 1e-9);
        assert!((share(10.0, -1e-6) - C_TIME).abs() < 1e-6);
    }

    /// A marked rise and fall of 6 V: the capacitor's current by the same parts, worked out here from the exact slope, comes off, and
    /// 2 mA of load stays.
    #[test]
    fn a_marked_move_leaves_the_load() {
        for sign in [1.0, -1.0] {
            let g = |x: f64| sign * 600.0 / ((1.0 + (-(x - 0.02) / 1e-3).exp()) * (1.0 + ((x - 0.03) / 1e-3).exp()));
            let (mut s, mut held, mut out) = (Slope::default(), Vec::new(), Vec::new());
            let (mut v, mut l) = (7.0 - 3.0 * sign, [0.0; 2]);
            for f in 0..60u64 {
                let mut new = Vec::new();
                for t in f * 1024..(f + 1) * 1024 {
                    let g = g(t as f64 / 4e5);
                    v += g / 4e5;
                    for (l, p) in l.iter_mut().zip(LATE) {
                        *l += (g - *l) / 4e5 / p.0;
                    }
                    s.volt(t, v);
                    new.push(Point { t, amps: 2e-3 + 46e-6 * in_move(v, g, &l, 7.0 - 3.0 * sign), volts: v, range: 1, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
                }
                s.take_off(&mut held, 46e-6, (7..14).contains(&f), |_| false);
                out.append(&mut held);
                held = new;
            }
            let worst = out.chunks(400).map(|c| (c.iter().map(|p| p.amps).sum::<f64>() / c.len() as f64 - 2e-3).abs()).fold(0.0, f64::max);
            assert!(worst < 60e-6, "{sign}: {worst}");
        }
    }

    /// A move that is over leaves nothing behind: 0.1 s after its last marked frame the same bits as without one.
    #[test]
    fn after_a_move_nothing_is_left() {
        let run = |mark: bool| {
            let mut s = Slope::default();
            let mut out = Vec::new();
            for f in 0..80u64 {
                let mut p: Vec<Point> = (f * 1024..(f + 1) * 1024)
                    .map(|t| Point { t, amps: 0.0, volts: 5.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 })
                    .collect();
                p.iter().for_each(|p| s.volt(p.t, 5.0 + (p.t as f64 / 900.0).sin() * 1e-3));
                s.take_off(&mut p, 46e-6, mark && f < 20, |_| false);
                out.extend(p.iter().map(|p| p.amps.to_bits()));
            }
            out
        };
        let (a, b) = (run(true), run(false));
        assert!(a[..20 * 1024] != b[..20 * 1024]);
        assert!(a[60 * 1024..] == b[60 * 1024..]);
    }

    /// One frame finds its noise 20 % too low while OUT+ makes a chance run of 5 times the real one over 100 us: the wide line
    /// stays. A move of OUT+ of 2 mV in 0.25 ms in the same frame is followed as ever.
    #[test]
    fn a_chance_run_in_a_quiet_frame_draws_nothing() {
        let run = |quiet: bool, bump: f64, ramp: f64| {
            let mut s = Slope::default();
            let (mut held, mut out, mut r) = (Vec::new(), Vec::new(), 1u32);
            for f in 0..100u64 {
                let mut new = Vec::new();
                for t in f * 1024..(f + 1) * 1024 {
                    r = r.wrapping_mul(1664525).wrapping_add(1013904223);
                    let size = if quiet && f > 88 { 1.6e-3 } else { 2e-3 };
                    let at = t as f64 - 92.0 * 1024.0 - 500.0;
                    let v = 5.0 + ((r >> 16) as f64 / 65536.0 - 0.5) * size + if at.abs() < 20.0 { -at * bump } else { 0.0 } + ramp * (at / 100.0).clamp(0.0, 1.0);
                    s.volt(t, v);
                    new.push(Point { t, amps: 0.0, volts: 5.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
                }
                s.take_off(&mut held, 46e-6, false, |_| false);
                out.append(&mut held);
                held = new;
            }
            out[20_000..98_000].iter().map(|p| p.amps.abs()).fold(0.0, f64::max)
        };
        let (none, chance, moved) = (run(true, 0.0, 0.0), run(true, 4.4e-5, 0.0), run(true, 0.0, 2e-3));
        assert!(none < 3e-6 && chance < 3e-6 && moved > 200e-6, "{none} {chance} {moved}");
    }

    /// A step of the set voltage of 20 mV, nothing connected and with 50 uA that come on inside it: OUT+ bends within 1 ms, and both windows of a line see
    /// the bend. What is left is noise, the edge of the load stays where it is.
    #[test]
    fn a_small_step_leaves_the_load_alone() {
        let (t0, c) = (6 * 1024 + 300u64, 46e-6);
        // Slope in V/s: up in 0.6 ms, back over 2.
        let g = |t: u64| {
            let x = t.saturating_sub(t0) as f64 / 400.0;
            20.0 * (x / 0.6).powi(2) * (-(x / 0.6)).exp()
        };
        for load in [0.0, 50e-6] {
            let (mut s, mut r, mut v, mut l, mut out, mut held) = (Slope::default(), 1u32, 3.3, [0.0; 2], Vec::new(), Vec::new());
            for f in 0..20u64 {
                let mut new = Vec::new();
                for t in f * 1024..(f + 1) * 1024 {
                    r = r.wrapping_mul(1664525).wrapping_add(1013904223);
                    v += g(t) / 4e5;
                    for (l, p) in l.iter_mut().zip(LATE) {
                        *l += (g(t) - *l) / 4e5 / p.0;
                    }
                    s.volt(t, v + ((r >> 16) as f64 / 65536.0 - 0.5) * 1e-3);
                    let amps = c * in_move(v, g(t), &l, 3.3) + if t >= t0 + 400 { load } else { 0.0 };
                    new.push(Point { t, amps, volts: v, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
                }
                if f == t0 / 1024 {
                    s.start(t0, false);
                }
                s.take_off_step(&mut held, c, (6..9).contains(&f), |t| t < t0);
                out.append(&mut held);
                held = new;
            }
            let worst = out[t0 as usize..].iter().map(|p| (p.amps - if p.t >= t0 + 400 { load } else { 0.0 }).abs()).fold(0.0, f64::max);
            assert!(worst < 60e-6, "{load}: {worst}, the capacitor took {}", c * g(t0 + 480));
            assert!(out[(t0 + 400) as usize].amps - out[(t0 + 399) as usize].amps > load - 1e-6, "the edge");
        }
    }

    /// A load step moves OUT+ little: the current keeps its edge, sample for sample.
    #[test]
    fn a_current_edge_stays_sharp() {
        let o = run(|_| 5.0, |x| if x < 0.0201 { 0.0 } else { 10e-3 }, 20);
        let k = (0.0201f64 * 4e5).ceil() as usize;
        assert!(o[k - 1].abs() < 2e-6 && (o[k] - 10e-3).abs() < 2e-6, "{} {}", o[k - 1], o[k]);
    }
}
