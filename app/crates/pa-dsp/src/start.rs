//! The charge of the unit's own capacitor at a start of the output, to the sample. The unit tells it in blocks of 1024
//! points (`LAG_START`); here its first and last sample are looked for in the current itself.
//!
//! The current belongs to the charge while it is off its rest by more than 1 % of the largest current of the start, or 6
//! times the noise of that rest. At the beginning the rest is the one before, at the end the one after: a load may draw then.
//! One sample far over it counts alone, near it only several together: noise that reaches it now and then is no charge. The
//! mark never ends before the voltage is up. A coarser range that the charge called up shows its own noise a while before or
//! after it: where that can be seen beside the largest current, the mark goes to the sample at which the range changed.
//!
//! A capacitor charges only while its voltage rises. A load that takes the whole current limit holds the voltage near 0 for as
//! long as it likes: that is no charge, the mark begins where the voltage leaves that floor. With a load the end is where the
//! voltage arrives.
//!
//! What the capacitor takes in the rise is off the current already. With a device that draws in the rise, all that is seen there
//! is the device's: its inrush, its converter as it starts (owner 12-26). Then only the moment the relay closes is marked: the
//! charge that goes between the device and our capacitor.

use crate::pair::Point;
use std::collections::VecDeque;

/// Points looked at before the unit's first block and behind its last: 4 and 8 ms. Then the rest after it: 5 ms.
const PRE: u64 = 1600;
/// The range may be up this long before: 20 ms.
const PRE_RANGE: u64 = 8000;
const POST: u64 = 3200;
const REST: u64 = 2000;
/// A charge longer than this, 4 s, is told as the unit does. A flat part of `FLAT` points before it is let go: 0.25 s.
const MOST: usize = 1_600_000;
const FLAT: usize = 100_000;
const FLAT_V: f64 = 0.02;
/// Current of the charge before the voltage rises: the contact and the range, 20 ms. What is earlier is the load's.
const AHEAD: u64 = 8000;
/// The voltage as the mean of this many points, and how far it is off its floor or its end: share of the step, volts.
const VAVG: usize = 40;
const VOFF: (f64, f64) = (0.0005, 0.002);
const VEND: f64 = 0.002;
/// The voltage stands still: at most this far off, volts, over this many points, 1 ms.
const STILL: usize = 400;
const VSTILL: f64 = 0.001;
/// Our own capacitor, farad, the time of a point, and the share of its charge over which what goes out is a device's.
const OWN_F: f64 = 44e-6;
const POINT_S: f64 = 2.5e-6;
const DEVICE: f64 = 0.25;
/// The relay's contact: over within this, 10 ms, the level after it from this on.
const CONTACT: usize = 4000;
const CONTACT_LEVEL: usize = 3000;
/// Under these volts with over these amps after the start: held down by a load.
const DOWN: (f64, f64) = (0.05, 1e-4);
/// The end by the current counts beside the arrival of the voltage if it is at most this far behind it: 0.5 ms.
const BOTH: u64 = 200;
/// A current after the start over this share of the largest is a load: the contact into it can be 15 times what it draws.
const LOADED: f64 = 0.01;
/// Share of the largest current, and of the voltage step.
const SHARE: f64 = 0.01;
/// Noise of a range that can be seen beside the largest current: MID is 0.3 to 0.7 % of a start in LOW.
const SEEN: f64 = 0.002;
/// The same before the charge: MID may still be up from before, that is no part of it. HIGH, lent for it, is 7 %.
const SEEN_BEFORE: f64 = 0.02;
/// The charge's own range is the one this far inside its edge. A finer one behind it is no longer the charge's.
const INSIDE: u64 = 400;
/// The first small step of the charge lies at most this far before the sample over the limit; the rest right before that.
const ONSET: usize = 200;
const ONSET_SHARE: f64 = 0.001;
/// What is left behind the change to a finer range, up to this many times the limit, is no charge: the change is the end.
const LEFT: f64 = 1.5;
/// `NEAR` of `RUN` points in a row over the limit, or one over it `ALONE` times.
const RUN: usize = 40;
const NEAR: usize = 4;
const ALONE: f64 = 3.0;

#[derive(Clone, Copy)]
struct P {
    t: u64,
    a: f64,
    v: f64,
    r: u8,
}

#[derive(Default)]
pub struct Starts {
    /// The points since a little before the start, valid ones only.
    pts: VecDeque<P>,
    span: Option<(u64, u64)>,
    /// The relay's contact, looked at before its points go: a load held the voltage down for long.
    touch: Option<(u64, u64)>,
    gone: bool,
    out: Vec<(u64, u64)>,
}

fn rest(p: &[P], of: fn(&P) -> f64) -> (f64, f64) {
    let n = p.len().max(1) as f64;
    let m = p.iter().map(of).sum::<f64>() / n;
    (m, (p.iter().map(|x| (of(x) - m).powi(2)).sum::<f64>() / n).sqrt())
}

/// The first point off `level` by more than `lim`, `it` in the order to look.
fn first_off<'a>(it: impl Iterator<Item = &'a P>, level: f64, lim: f64) -> Option<u64> {
    let mut near: VecDeque<(usize, u64)> = VecDeque::new();
    for (k, p) in it.enumerate() {
        let d = (p.a - level).abs();
        if d <= lim {
            continue;
        }
        while near.front().is_some_and(|n| n.0 + RUN <= k) {
            near.pop_front();
        }
        near.push_back((k, p.t));
        if d > ALONE * lim || near.len() >= NEAR {
            return near.front().map(|n| n.1);
        }
    }
    None
}

/// The last point of the charge's range `own`, looking away from the charge, if that range is coarser than `rest` and its
/// noise can be seen.
fn range_edge<'a>(it: impl Iterator<Item = &'a P>, own: u8, rest: u8, level: f64, seen: f64) -> Option<u64> {
    let up = it.take_while(|p| p.r == own && own > rest && p.a != 0.0); // exactly 0: behind the open relay
    let (mut n, mut q, mut t) = (0.0, 0.0, None);
    for p in up {
        n += 1.0;
        q += (p.a - level).powi(2);
        t = Some(p.t);
    }
    t.filter(|_| (q / n).sqrt() > seen)
}

/// From point `i` back to where the current left the rest right before it.
fn onset(p: &[P], i: usize, top: f64) -> usize {
    if i < 2 * ONSET + 200 {
        return i;
    }
    let (m, s) = rest(&p[i - 2 * ONSET - 200..i - ONSET], |x| x.a);
    let lim = (ONSET_SHARE * top).max(6.0 * s);
    let mut k = i;
    while k > i - ONSET && (p[k - 1].a - m).abs() > lim {
        k -= 1;
    }
    if k > i - ONSET {
        k
    } else {
        i
    }
}

/// Where the voltage leaves its floor for `end` and where it has arrived: times. `end`: its level after the start.
fn rise(p: &[P], end: f64) -> Option<(u64, u64)> {
    let n = p.len().checked_sub(VAVG)?;
    let mut sum: f64 = p[..VAVG].iter().map(|x| x.v).sum();
    let mut avg = Vec::with_capacity(n);
    for k in 0..n {
        avg.push(sum / VAVG as f64);
        sum += p[k + VAVG].v - p[k].v;
    }
    let low = avg.iter().copied().fold(f64::MAX, f64::min);
    let half = avg.iter().position(|v| *v >= (low + end) / 2.0)?;
    // The last place before the rise where the voltage stood still for `STILL`: what a load holds is not 0, and rises with the limit.
    let still = (STILL..=half).rev().find(|k| (avg[*k] - avg[*k - STILL]).abs() <= VSTILL);
    let floor = still.map_or(low, |k| avg[k - STILL..=k].iter().sum::<f64>() / (STILL + 1) as f64);
    let (off, near) = ((VOFF.0 * (end - floor)).max(VOFF.1), (VEND * (end - floor)).max(VOFF.1));
    let a = avg[..=half].iter().rposition(|v| *v <= floor + off)?;
    // A start to a few millivolts is at its end before it is off its floor.
    let b = avg.iter().rposition(|v| (*v - end).abs() > near)?.max(a);
    Some((p[a + VAVG - 1].t, p[(b + VAVG - 1).min(p.len() - 1)].t))
}

/// What can be seen as the relay closes, within `CONTACT` points of `from`, the unit's first word of the start: first and last.
/// None: nothing over the noise. A device that takes the current later, 15 ms on, is not looked at.
fn contact(p: &[P], from: u64) -> Option<(u64, u64)> {
    let i = p.partition_point(|q| q.t < from);
    let w = p.get(i..i + CONTACT)?;
    let (m, s) = rest(&w[CONTACT_LEVEL..], |x| x.a);
    let top = w.iter().map(|x| (x.a - m).abs()).fold(0.0, f64::max);
    let lim = (SHARE * top).max(6.0 * s);
    let on = |x: &&P| x.a != 0.0; // exactly 0: behind the open relay
    let (a, b) = (first_off(w.iter().filter(on), m, lim)?, first_off(w.iter().rev().filter(on), m, lim)?);
    (b > a).then_some((a, b))
}

impl Starts {
    /// A block of the unit's mark: first and last point.
    pub fn block(&mut self, s: (u64, u64)) {
        match &mut self.span {
            // Lost blocks in between do not make it two.
            Some(l) if s.0 <= l.1 + POST && s.0 >= l.0 => l.1 = s.1,
            Some(_) => {
                self.finish();
                self.span = Some(s);
            }
            None => self.span = Some(s),
        }
    }

    pub fn push(&mut self, p: &Point) {
        if self.pts.back().is_some_and(|q| p.t < q.t) {
            self.pts.clear(); // the unit counts from 0 again
            self.span = None;
        }
        if p.ok {
            self.pts.push_back(P { t: p.t, a: p.amps, v: p.volts, r: p.range });
        }
        match self.span {
            None => {
                while self.pts.front().is_some_and(|q| q.t + PRE_RANGE + 2048 < p.t) {
                    self.pts.pop_front();
                }
            }
            Some(s) if p.t <= s.1 + POST && self.pts.len() % FLAT == 0 && self.pts.len() >= 2 * FLAT => self.let_go(s),
            Some(s) if p.t > s.1 + POST + REST || self.pts.len() > MOST => self.finish(),
            _ => {}
        }
    }

    /// No more points.
    pub fn end(&mut self) {
        self.finish();
    }

    pub fn take(&mut self) -> Vec<(u64, u64)> {
        std::mem::take(&mut self.out)
    }

    /// The oldest points go while the voltage stands still in them: a load holds it down.
    fn let_go(&mut self, s: (u64, u64)) {
        let (lo, hi) = self.pts.iter().take(FLAT + 2 * PRE_RANGE as usize).filter(|p| p.a != 0.0).fold((f64::MAX, f64::MIN), |m, p| (m.0.min(p.v), m.1.max(p.v)));
        // The contact may still show OUT+ as it was: only what comes after it counts.
        let late = self.pts.iter().skip(FLAT / 2).take(FLAT / 2 + 2 * PRE_RANGE as usize).fold((f64::MAX, f64::MIN), |m, p| (m.0.min(p.v), m.1.max(p.v)));
        if hi - lo > 5.0 * FLAT_V || late.1 - late.0 > FLAT_V {
            return;
        }
        if !self.gone {
            self.touch = contact(self.pts.make_contiguous(), s.0);
            self.gone = true;
        }
        self.pts.drain(..FLAT);
        let from = self.pts.front().map_or(s.0, |p| p.t) + PRE_RANGE + 400;
        self.span = Some((s.0.max(from), s.1));
    }

    fn finish(&mut self) {
        let Some(s) = self.span.take() else { return };
        let (touch, gone) = (self.touch.take(), std::mem::take(&mut self.gone));
        let e = self.edges(s, touch, gone);
        if !self.stays_down() {
            let e = e.unwrap_or(s);
            if e.1 > e.0 {
                self.out.push(e);
            }
        }
        let keep = self.pts.back().map_or(0, |p| p.t.saturating_sub(PRE_RANGE));
        self.pts.retain(|p| p.t >= keep);
    }

    /// The limit is under what the load takes: the voltage never comes up, nothing is charged. The unit tells a start for as
    /// long as that lasts, so the last points decide, also while it goes on.
    fn stays_down(&self) -> bool {
        let end: Vec<P> = self.pts.iter().rev().take(REST as usize).copied().collect();
        if end.len() < 200 {
            return false;
        }
        let (ie, ve) = (rest(&end, |x| x.a), rest(&end, |x| x.v).0);
        ve < DOWN.0 && ie.0 > DOWN.1.max(6.0 * ie.1)
    }

    fn edges(&mut self, s: (u64, u64), touch: Option<(u64, u64)>, gone: bool) -> Option<(u64, u64)> {
        let p: &[P] = self.pts.make_contiguous();
        let at = |t: u64| p.partition_point(|q| q.t < t);
        let (i, j, k) = (at(s.0.saturating_sub(PRE)), at(s.1 + POST), p.len());
        if j <= i + RUN || k < j + 200 {
            return None; // cut off before it was over
        }
        let w = &p[i..j];
        let (before, after) = (&p[i.saturating_sub(400)..i + 40], &p[j..k]);
        let ((ib, sb), (ie, se)) = (rest(before, |x| x.a), rest(after, |x| x.a));
        let (vb, ve) = (rest(before, |x| x.v).0, rest(after, |x| x.v).0);
        let top = w.iter().map(|x| (x.a - ib).abs().max((x.a - ie).abs())).fold(0.0, f64::max);
        let a = first_off(w.iter(), ib, (SHARE * top).max(6.0 * sb));
        let b = first_off(w.iter().rev(), ie, (SHARE * top).max(6.0 * se));
        let up = SHARE * (ve - vb).abs();
        let v = w.iter().rev().find(|x| (x.v - ve).abs() > up).map(|x| x.t);
        let (mut a, mut b) = (a.map_or(s.0, |a| p[onset(p, at(a), top)].t), b.max(v).unwrap_or(s.1));
        let e = at(b).min(k - 1);
        let inside = p[at(b.saturating_sub(INSIDE)).min(k - 1)].r;
        if p[e].r < inside {
            if let Some(d) = (0..e).rev().find(|d| p[*d].r >= inside) {
                let left = p[d + 1..=e].iter().map(|x| (x.a - ie).abs()).fold(0.0, f64::max);
                if left <= LEFT * (SHARE * top).max(6.0 * se) {
                    b = p[d].t.max(v.unwrap_or(0));
                }
            }
        }
        let mut held = false;
        // Its floor counts from where the current begins: behind the open relay the voltage reads 0, under a load's 10 mV.
        if let Some((up, there)) = rise(&p[at(a).min(k - 1)..k], ve) {
            let (n0, n1) = (at(up), at(there).min(k - 1));
            let out = p[n0..=n1].iter().map(|x| x.a - ib).sum::<f64>().abs() * POINT_S;
            if out > DEVICE * OWN_F * (p[n1].v - p[n0].v).abs() {
                return touch.or_else(|| contact(p, s.0).filter(|_| !gone)).or(Some((a, a)));
            }
            held = up > a + AHEAD;
            if held {
                a = up;
            }
            if ie.abs() > LOADED * top {
                // Both together: the current's own end where it lies right by the arrival of the voltage, else the voltage.
                let end = if b > there && b - there <= BOTH { b } else { there };
                return (end > a).then_some((a, end));
            }
        }
        // The range at rest: LOW before a start and after one without a load, else what the load keeps.
        let (first, last) = (at(s.0.saturating_sub(PRE_RANGE)), p[k - 1].r);
        if let Some(t) = range_edge(p[at(b + 1)..k].iter(), p[at(b.saturating_sub(INSIDE)).min(k - 1)].r.max(p[at(b).min(k - 1)].r), last, ie, SEEN * top) {
            b = t;
        }
        if held {
            return (b > a).then_some((a, b)); // the range was up long before the voltage
        }
        if let Some(t) = range_edge(p[first..at(a)].iter().rev(), p[at(a + INSIDE).min(k - 1)].r, p[first].r.min(last), ib, SEEN_BEFORE * top) {
            a = t;
        }
        (b > a).then_some((a, b))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::pair::Cause;

    /// A start: 0 before, a charge from `a` to `b` exactly, `load` after it. Noise `n0` at rest, `n1` in the charge.
    fn run(a: u64, b: u64, load: f64, n0: f64, n1: f64) -> Vec<(u64, u64)> {
        let (mut s, mut x) = (Starts::default(), 1u32);
        let mut rnd = move || {
            let mut g = 0.0;
            for _ in 0..12 {
                x ^= x << 13;
                x ^= x >> 17;
                x ^= x << 5;
                g += x as f64 / u32::MAX as f64;
            }
            g - 6.0
        };
        let (b0, b1) = (a / 1024, b / 1024);
        for t in 0..60_000u64 {
            if t % 1024 == 0 && t / 1024 >= b0 && t / 1024 <= b1 {
                s.block((t, t + 1023));
            }
            let on = t >= a && t <= b;
            let edge = t == a || t == b;
            let amps = if edge { 5e-3 } else if on { 1e-3 + n1 * rnd() } else { (if t > b { load } else { 0.0 }) + n0 * rnd() };
            let volts = if t < a { 0.0 } else if t >= b { 5.0 } else { 5.0 * (t - a) as f64 / (b - a) as f64 };
            s.push(&Point { t, amps, volts, range: 0, ok: true, skip: false, v_only: false, cause: Cause::default(), own: false, watts: 0.0 });
        }
        s.end();
        s.take()
    }

    #[test]
    fn both_edges_to_the_sample() {
        for (a, b) in [(20_000, 32_000), (20_480, 32_767), (21_503, 30_721), (20_001, 24_002)] {
            assert_eq!(run(a, b, 0.0, 1e-6, 1e-4), vec![(a, b)]);
        }
    }

    #[test]
    fn a_load_after_it_does_not_hold_it() {
        assert_eq!(run(20_100, 31_900, 1e-3, 1e-6, 1e-4), vec![(20_100, 31_900)]);
        assert_eq!(run(20_100, 31_900, 50e-3, 2e-6, 1e-4), vec![(20_100, 31_900)]);
    }

    /// A device draws while the voltage rises, some hold it at 10 mV before for `hold` points: only the relay's contact is ours.
    #[test]
    fn with_a_device_only_the_contact_is_marked() {
        for (hold, held) in [(7_000u64, 0.010), (20_000u64, 0.010), (290_000, 0.010), (900_000, 0.010), (52_000, 0.023), (27_000, 0.040)] {
            let mut s = Starts::default();
            let (on, up, there) = (20_000u64, 20_000 + hold, 20_000 + hold + 40_000);
            for t in 0..there + 20_000 {
                if t % 1024 == 0 && t + 1024 > on && t <= there {
                    s.block((t, t + 1023));
                }
                let n = ((t * 7919) % 1000) as f64 / 1000.0 - 0.5;
                let (amps, volts) = if t < on { (0.0, 0.0) } else if t < on + 80 { (1.5, 0.010) } else if t < on + 6000 { (0.003 + 4e-3 * n, 0.010 + 1e-3 * n) } else if t < up { (0.130 + 4e-3 * n, held + 1e-3 * n) } else if t < there { (0.104 + 4e-3 * n, held + (7.68 - held) * (t - up) as f64 / 40_000.0 + 1e-3 * n) } else { (0.100 + 4e-3 * n, 7.68 + 1e-3 * n) };
                s.push(&Point { t, amps, volts, range: 2, ok: true, skip: false, v_only: false, cause: Cause::default(), own: false, watts: 0.0 });
            }
            s.end();
            let o = s.take();
            assert_eq!(o.len(), 1, "{o:?}");
            assert_eq!(o[0], (on, on + 79), "hold {hold}");
        }
    }

    #[test]
    fn a_limit_under_the_load_charges_nothing() {
        // Told to its end, cut off, and for longer than is kept.
        for (told, n) in [(100_000u64, 120_000u64), (90_000, 90_000), (2_000_000, 2_000_000)] {
        let mut s = Starts::default();
        for t in 0..n {
            if t % 1024 == 0 && (20_000..told).contains(&t) {
                s.block((t, t + 1023));
            }
            let n = ((t * 7919) % 1000) as f64 / 1000.0 - 0.5;
            let (amps, volts) = if t < 20_000 { (1e-6 * n, 0.0) } else { (0.051 + 2e-3 * n, 0.0106 + 1e-3 * n) };
            s.push(&Point { t, amps, volts, range: 2, ok: true, skip: false, v_only: false, cause: Cause::default(), own: false, watts: 0.0 });
        }
        s.end();
        assert!(s.take().is_empty());
        }
    }

    /// A start to a few millivolts, slowly: the voltage leaves its floor and arrives in the same 2 mV.
    #[test]
    fn a_start_to_a_few_millivolts() {
        for end in [1e-3, 2e-3, 2.5e-3, 3e-3, 3.5e-3, 4e-3, 6e-3] {
            let mut s = Starts::default();
            for t in 0..60_000u64 {
                if t % 1024 == 0 && (20_000..40_000).contains(&t) {
                    s.block((t, t + 1023));
                }
                let x = (t.saturating_sub(20_480) as f64 / 16_000.0).min(1.0);
                s.push(&Point { t, amps: if x > 0.0 && x < 1.0 { 1e-5 } else { 0.0 }, volts: end * x, range: 0, ok: true, skip: false, v_only: false, cause: Cause::default(), own: false, watts: 0.0 });
            }
            s.end();
            assert!(s.take().iter().all(|o| o.0 < o.1), "{end}");
        }
    }

    #[test]
    fn cut_off_it_is_told_as_the_unit_does() {
        let mut s = Starts::default();
        s.block((1024, 2047));
        s.end();
        assert_eq!(s.take(), vec![(1024, 2047)]);
        assert!(s.take().is_empty());
    }
}
