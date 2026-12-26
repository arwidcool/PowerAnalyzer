//! The charge of the unit's own capacitor at a start of the output, to the sample. The unit tells it in blocks of 1024
//! points (`LAG_START`); here its first and last sample are looked for in the current itself.
//!
//! The current belongs to the charge while it is off its rest by more than 1 % of the largest current of the start, or 6
//! times the noise of that rest. At the beginning the rest is the one before, at the end the one after: a load may draw then.
//! One sample far over it counts alone, near it only several together: noise that reaches it now and then is no charge. The
//! mark never ends before the voltage is up. A coarser range that the charge called up shows its own noise a while before or
//! after it: where that can be seen beside the largest current, the mark goes to the sample at which the range changed.

use crate::pair::Point;
use std::collections::VecDeque;

/// Points looked at before the unit's first block and behind its last: 4 and 8 ms. Then the rest after it: 5 ms.
const PRE: u64 = 1600;
/// The range may be up this long before: 20 ms.
const PRE_RANGE: u64 = 8000;
const POST: u64 = 3200;
const REST: u64 = 2000;
/// A start longer than this, 2 s, is told as the unit does.
const MOST: usize = 800_000;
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

    fn finish(&mut self) {
        let Some(s) = self.span.take() else { return };
        let e = self.edges(s);
        self.out.push(e.unwrap_or(s));
        let keep = self.pts.back().map_or(0, |p| p.t.saturating_sub(PRE_RANGE));
        self.pts.retain(|p| p.t >= keep);
    }

    fn edges(&mut self, s: (u64, u64)) -> Option<(u64, u64)> {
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
        // The range at rest: LOW before a start and after one without a load, else what the load keeps.
        let (first, last) = (at(s.0.saturating_sub(PRE_RANGE)), p[k - 1].r);
        if let Some(t) = range_edge(p[at(b + 1)..k].iter(), p[at(b.saturating_sub(INSIDE)).min(k - 1)].r.max(p[at(b).min(k - 1)].r), last, ie, SEEN * top) {
            b = t;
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
            let amps = if edge { 5e-3 } else if on { 2e-3 + n1 * rnd() } else { (if t > b { load } else { 0.0 }) + n0 * rnd() };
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

    #[test]
    fn cut_off_it_is_told_as_the_unit_does() {
        let mut s = Starts::default();
        s.block((1024, 2047));
        s.end();
        assert_eq!(s.take(), vec![(1024, 2047)]);
        assert!(s.take().is_empty());
    }
}
