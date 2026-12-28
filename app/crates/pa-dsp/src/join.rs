//! Current that the range cannot read: more flows back into the unit than the lower end of LOW (-12.5 uA) or MID (-1.25 mA), as in
//! every fall of the voltage with the capacitor on OUT+. The owner's rule (12-26): what can be read is shown as read, the rest is a
//! straight line from the level before to the level after, no hole and no 0. Back only after `WAIT` (a source on the posts): 0.
//! Points in such a stretch are given once it ends, at most `WAIT` later. A short pause next to it is part of it (`pair::Pause`).

use crate::pair::{Cause, Point};
use std::collections::VecDeque;

/// Points at 400,000 a second. Readable this long: the stretch is over, its mean is the level after it.
const BACK: usize = 200;
/// The level before: the mean of up to 10 ms, one period of the mains hum, that end 3 ms before the stretch. The last 3 ms have the
/// first edge of the fall [V] 26.1050.
const LEVEL: usize = 4_000;
const EDGE: usize = 1_200;
/// Longest stretch that is joined, 0.3 s. Falls of 1 to 11 V: 22 to 268 ms.
const WAIT: usize = 120_000;

#[derive(Default)]
pub struct Join {
    /// Current and range of the last readable points.
    before: VecDeque<(f64, u8)>,
    held: Vec<Point>,
    /// Readable points at the end of `held`.
    good: usize,
    /// Nothing readable for `WAIT`: 0 until something is.
    long: bool,
}

impl Join {
    /// Points in time order. Gives the number of points that got a value they did not have.
    pub fn push(&mut self, p: Point, out: &mut Vec<Point>) -> u64 {
        let below = p.v_only && p.cause == Cause::Below;
        if self.long {
            if !below {
                self.long = false;
                self.know(&p);
                out.push(p);
                return 0;
            }
            out.push(with(p, 0.0));
            return 1;
        }
        if self.held.is_empty() && !below {
            self.know(&p);
            out.push(p);
            return 0;
        }
        self.good = if p.ok { self.good + 1 } else if below { 0 } else { self.good };
        self.held.push(p);
        if self.good >= BACK {
            let end = self.held.len() - self.good;
            let (s, n) = self.held.iter().rev().filter(|p| p.ok).take(BACK).fold((0.0, 0), |(s, n), p| (s + p.amps, n + 1));
            debug_assert!(end > 0);
            return self.give(s / n as f64, out);
        }
        if self.held.len() >= WAIT {
            self.long = true;
            return self.give(0.0, out);
        }
        0
    }

    /// The end of the data or a hole: the line ends at what was read last, else at 0.
    pub fn end(&mut self, out: &mut Vec<Point>) -> u64 {
        let (s, k) = self.held.iter().rev().take(self.good).filter(|p| p.ok).fold((0.0, 0), |(s, k), p| (s + p.amps, k + 1));
        let n = self.give(if k > 0 { s / k as f64 } else { 0.0 }, out);
        self.before.clear();
        self.long = false;
        n
    }

    fn know(&mut self, p: &Point) {
        if p.ok {
            if self.before.len() >= LEVEL + EDGE {
                self.before.pop_front();
            }
            self.before.push_back((p.amps, p.range));
        }
    }

    fn give(&mut self, after: f64, out: &mut Vec<Point>) -> u64 {
        let Some(last) = self.held.iter().rposition(|p| p.cause == Cause::Below && p.v_only) else {
            out.append(&mut self.held);
            self.good = 0;
            return 0;
        };
        // Too short a past, as at the start of the data: what there is, else the level after.
        let n = self.before.len();
        let use_ = if n >= 2 * EDGE { n - EDGE } else { n };
        // A level out of a coarser range than the one after it is off by more than the line is worth: tens of uA in MID.
        let fine = self.held[last..].iter().find(|p| p.ok).map_or(2, |p| p.range);
        let known = use_ > 0 && self.before.iter().take(use_).all(|b| b.1 <= fine);
        let from = if known { self.before.iter().take(use_).map(|b| b.0).sum::<f64>() / use_ as f64 } else { after };
        let (a, b) = (self.held[0].t as f64 - 1.0, self.held[last].t as f64 + 1.0);
        let mut set = 0;
        self.before.clear();
        for p in std::mem::take(&mut self.held) {
            let q = if p.v_only && p.cause == Cause::Below {
                set += 1;
                with(p, from + (after - from) * (p.t as f64 - a) / (b - a))
            } else {
                self.know(&p);
                p
            };
            out.push(q);
        }
        self.good = 0;
        set
    }
}

fn with(p: Point, amps: f64) -> Point {
    Point { amps, ok: true, v_only: false, cause: Cause::default(), ..p }
}
