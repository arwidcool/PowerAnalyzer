//! The charge the output capacitor takes when LOW changes to MID ahead of a voltage move.
//!
//! LOW's shunt goes out of the path, so the LDO stands higher by that shunt times the current through it. The loop needs
//! 0.1 ms to follow, and what flows until then goes into the capacitor on OUT+. A linear answer to a known step:
//! `A + B * i0`, i0 the raw LOW current before the change. Fitted on 126 changes [V] 26.404.
//!
//! Taken off only where it is proven to be that: the unit marks a move, LOW was steady up to the change, i0 is inside
//! the measured range, and OUT+ shows the charge. Everything else stays as measured, a load step above all.

use crate::pair::Point;
use std::collections::VecDeque;
use std::ops::Range;

/// First point with a value, after the change, and uA per point of 2.5 us from there.
const FIRST: u64 = 2;
const A: [f64; 20] = [
    -558., -912., -1133., -1114., -1120., -1164., -948., -914., -941., -807., -779., -708., -632., -571., -520., -426., -400., -375.,
    -371., -309.,
];
/// uA per uA.
const B: [f64; 20] = [
    70.85, 67.17, 63.10, 56.28, 50.37, 44.96, 36.34, 30.71, 26.26, 19.55, 14.75, 9.84, 5.08, 0.66, -3.21, -7.29, -9.85, -11.50, -11.70,
    -10.51,
];
/// Raw LOW current the shape was measured at, uA.
const I0: Range<f64> = 50.0..95.0;
/// LOW samples before the change: all of them for i0 but the last few, which must lie near it, uA.
const PRE: usize = 60;
const LAST: usize = 6;
const NEAR: f64 = 12.0;
/// OUT+ must rise by this, V: the smallest seen was 1.26 mV, with no charge it is 0.2.
const BUMP: f64 = 0.8e-3;
/// Voltage samples kept: a frame and 300 us.
const VOLTS: usize = 2300;

#[derive(Default)]
pub struct Kick {
    low: VecDeque<f64>,
    volts: VecDeque<(u64, f64)>,
    /// Time of the change and i0; then whether it is proven.
    at: Option<(u64, f64)>,
    on: Option<bool>,
    /// First value after the charge, or after MID's end behind it.
    end: Option<u64>,
    /// First slot out of LOW.
    mid: Option<u64>,
}

impl Kick {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    pub fn volt(&mut self, t: u64, v: f64) {
        if self.volts.len() == VOLTS {
            self.volts.pop_front();
        }
        self.volts.push_back((t, v));
    }

    /// Every current slot. `raw` in uA, nominal scale, no value when the sample has none.
    pub fn current(&mut self, t: u64, range: u8, raw: Option<f64>) {
        if range == 0 {
            self.mid = None;
            if let Some(x) = raw {
                if self.low.len() == PRE {
                    self.low.pop_front();
                }
                self.low.push_back(x);
            }
            return;
        }
        // A slot without a value may be the zero check of another range: LOW is back right after it.
        let t0 = *self.mid.get_or_insert(t);
        if raw.is_none() {
            return;
        }
        if self.low.is_empty() {
            if self.end.is_none() && self.at.is_some_and(|a| t >= a.0 + FIRST + A.len() as u64) {
                self.end = Some(t);
            }
            return;
        }
        self.end = None;
        if range == 1 && self.low.len() == PRE {
            let (a, b) = self.low.make_contiguous().split_at(PRE - LAST);
            let i0 = a.iter().sum::<f64>() / a.len() as f64;
            let steady = b.iter().all(|x| (x - i0).abs() < NEAR);
            (self.at, self.on) = ((steady && I0.contains(&i0)).then_some((t0, i0)), None);
        }
        self.low.clear();
    }

    fn proven(&self, moving: bool) -> bool {
        self.on.unwrap_or_else(|| moving && self.at.is_some_and(|a| bump(&self.volts, a.0) > BUMP))
    }

    /// From the change to the first value after it, when OUT+ took the charge.
    pub fn time(&self, moving: bool) -> Option<(u64, u64)> {
        self.at.filter(|_| self.proven(moving)).map(|a| (a.0, self.end.unwrap_or(a.0 + 80)))
    }

    /// Take it off the points. Gives the times where it is off: the slope of OUT+ shows the same charge. `moving`: the unit marks a move in the frame of these points or the next one.
    pub fn take_off(&mut self, pts: &mut [Point], moving: bool) -> Range<u64> {
        let (Some((t0, i0)), Some(last)) = (self.at, pts.last().map(|p| p.t)) else { return 0..0 };
        if last < t0 + FIRST {
            return 0..0;
        }
        let on = self.proven(moving);
        self.on = Some(on);
        if on {
            for p in pts.iter_mut().filter(|p| p.ok && p.range == 1 && p.t >= t0 + FIRST) {
                let k = (p.t - t0 - FIRST) as usize;
                if k < A.len() {
                    p.amps -= (A[k] + B[k] * i0) * 1e-6;
                }
            }
        }
        if !on || self.end.is_some_and(|e| last >= e) {
            self.at = None;
        }
        if on { t0 + FIRST..t0 + FIRST + A.len() as u64 } else { 0..0 }
    }
}

/// OUT+ 5 to 40 us after the change, less that of the 300 us before it.
fn bump(v: &VecDeque<(u64, f64)>, t0: u64) -> f64 {
    let m = |a: u64, b: u64| {
        let (s, n) = v.iter().filter(|x| x.0 >= a && x.0 < b).fold((0.0, 0), |(s, n), x| (s + x.1, n + 1));
        (n > 4).then(|| s / n as f64)
    };
    match (m(t0 + 2, t0 + 16), m(t0.saturating_sub(120), t0.saturating_sub(6))) {
        (Some(a), Some(b)) => a - b,
        _ => 0.0,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// 60 uA in LOW, the change at 200, then `after` in MID. Returns what is left at each point.
    fn run(bump: f64, moving: bool, last_low: f64, after: impl Fn(u64) -> f64) -> Vec<f64> {
        let mut k = Kick::default();
        let mut p = Vec::new();
        for t in 0..400u64 {
            k.volt(t, 5.0 + if (200..216).contains(&t) { bump } else { 0.0 });
            let r = (t >= 200) as u8;
            let raw = if t > 197 { last_low } else { 60.0 };
            k.current(t, r, Some(raw));
            p.push(Point { t, amps: after(t), volts: 5.0, range: r, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        }
        // in two parts, as frames come
        let (a, b) = p.split_at_mut(207);
        k.take_off(a, moving);
        k.take_off(b, moving);
        p.iter().map(|p| p.amps).collect()
    }

    fn charge(t: u64) -> f64 {
        if (202..222).contains(&t) { (A[(t - 202) as usize] + B[(t - 202) as usize] * 60.0) * 1e-6 } else { 0.0 }
    }

    #[test]
    fn the_charge_goes_the_load_stays() {
        let o = run(2e-3, true, 60.0, |t| 1e-3 + charge(t));
        assert!(o.iter().all(|x| (x - 1e-3).abs() < 1e-9));
    }

    /// No move, no charge on OUT+, or a load that rose just before the change: not one sample is touched.
    #[test]
    fn a_load_step_is_left_alone() {
        for (b, m, l) in [(2e-3, false, 60.0), (0.0, true, 60.0), (-2e-3, true, 60.0), (2e-3, true, 300.0)] {
            assert!(run(b, m, l, |_| 5e-3).iter().all(|x| *x == 5e-3), "{b} {m} {l}");
        }
    }
}
