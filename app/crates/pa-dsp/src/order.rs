//! The sample order with 800,000 current and 200,000 voltage readings a second (header `sps` 1,000,000).
//!
//! 1 us a slot. The channel is in the flag byte: the order can shift, its place says nothing. Point k holds the slots that
//! start in 2.5 k to 2.5 (k + 1) us: its current is the mean of the valid ones, one is enough. After a change of range
//! inside it, those of the newer range. At the end, with all corrections made, each point keeps two samples and hands one too many to
//! the next (`Parts`). The voltage is on the line between the readings before and after it.

use crate::pair::{cause_of, Cause, Pairer, Point, Slot, POINT, SKIP_MAX};
use pa_proto::{Channel, SampleState};
use std::collections::VecDeque;

/// Voltage readings are 4 and 6 us apart. With one of them missing the line still holds, over more it does not: 12 us.
const LINE: u64 = 48;
/// At an end or hole one reading counts for the points this near: 6 us.
const NEAR: u64 = 24;

/// Slots are 4 or 5 of the 10 a point has: three of them start in it at most.
const CODES: usize = 3;

/// The valid current codes of one point. Not a `Vec`: one for each of 400,000 points a second was half of the live engine's time.
#[derive(Clone, Copy, Default)]
struct Codes {
    c: [u16; CODES],
    /// Where in the point each one starts, 0.25 us.
    at: [u8; CODES],
    n: u8,
}

impl Codes {
    fn push(&mut self, c: u16, at: u8) {
        self.c[self.n as usize] = c;
        self.at[self.n as usize] = at;
        self.n += 1;
    }
    fn clear(&mut self) {
        self.n = 0;
    }
    fn is_empty(&self) -> bool {
        self.n == 0
    }
    fn mean(&self, f: impl Fn(u16) -> f64) -> f64 {
        self.c[..self.n as usize].iter().map(|&c| f(c)).sum::<f64>() / self.n as f64
    }
}

/// What the samples of a point were converted to, until the point is finished.
#[derive(Clone, Copy)]
struct Part {
    t: u64,
    a: [f64; CODES],
    at: [u8; CODES],
    n: u8,
    /// The clock did not pause between the point before and this one.
    joined: bool,
}

/// A point has 1, 2 or 3 samples and counts the same in every mean, charge and export: the first sample after a voltage reads high, and
/// HIGH read 0.13 mA too much [V] 12-25. 40 samples come in 20 points, so each can have two.
#[derive(Default)]
pub struct Parts(VecDeque<Part>);

/// Current samples of a finished point.
const PAIR: usize = 2;

impl Parts {
    /// Two samples of `amps`, for the tests of the parts that look into them.
    #[cfg(test)]
    pub fn push(&mut self, t: u64, amps: f64) {
        self.push_two(t, |_| amps);
    }

    /// The same by their time, 0.25 us.
    #[cfg(test)]
    pub fn push_two(&mut self, t: u64, amps: impl Fn(u64) -> f64) {
        let mut x = Part { t, a: [0.0; CODES], at: [0; CODES], n: 2, joined: true };
        (x.a[0], x.a[1], x.at[1]) = (amps(t * POINT), amps(t * POINT + 5), 5);
        self.0.push_back(x);
    }

    pub fn clear(&mut self) {
        self.0.clear();
    }

    /// `less(time)` off every single sample of point `t`, the time in 0.25 us. The mean of it, none when the samples are not kept.
    pub fn take(&mut self, t: u64, less: impl Fn(u64) -> f64) -> Option<f64> {
        let k = self.0.binary_search_by(|x| x.t.cmp(&t)).ok()?;
        let x = &mut self.0[k];
        let n = x.n as usize;
        let mut sum = 0.0;
        for (a, at) in x.a[..n].iter_mut().zip(x.at) {
            let l = less(t * POINT + at as u64);
            *a -= l;
            sum += l;
        }
        Some(sum / n as f64)
    }

    /// The newest point here.
    pub fn last(&self) -> Option<u64> {
        self.0.back().map(|x| x.t)
    }

    /// Every single sample of points `from` to `to`: its time and value.
    pub fn each(&self, from: u64, to: u64) -> impl Iterator<Item = (u64, f64)> + '_ {
        let k = self.0.partition_point(|x| x.t < from);
        self.0.range(k..).take_while(move |x| x.t <= to).flat_map(|x| (0..x.n as usize).map(move |i| (x.t * POINT + x.at[i] as u64, x.a[i])))
    }

    /// `pts` are corrected: a sample past two goes on to the next point with its own point's correction, at most two points' worth late and
    /// never across a pause, a gap or a change of range. No sample changes and none is left out.
    pub fn share(&mut self, pts: &mut [Point]) {
        let mut own: Vec<Option<Part>> = Vec::with_capacity(pts.len());
        for p in pts.iter() {
            while self.0.front().is_some_and(|x| x.t < p.t) {
                self.0.pop_front();
            }
            own.push(self.0.front().filter(|x| p.ok && x.t == p.t).copied());
        }
        let (mut late, mut k) = ([0.0; PAIR], 0);
        for i in 0..pts.len() {
            let Some(x) = own[i] else { continue };
            let n = x.n as usize;
            let fix = pts[i].amps - x.a[..n].iter().sum::<f64>() / n as f64;
            let mut all = [0.0; PAIR + CODES];
            all[..k].copy_from_slice(&late[..k]);
            for (to, a) in all[k..].iter_mut().zip(&x.a[..n]) {
                *to = a + fix;
            }
            let m = k + n;
            let on = own.get(i + 1).is_some_and(|y| y.is_some_and(|y| y.joined && y.t == x.t + 1)) && pts[i + 1].range == pts[i].range;
            k = if on { m.saturating_sub(PAIR).min(PAIR) } else { 0 };
            if m != n || k > 0 {
                pts[i].amps = all[..m - k].iter().sum::<f64>() / (m - k) as f64;
            }
            late[..k].copy_from_slice(&all[m - k..m]);
        }
    }
}

/// The slots of one point.
#[derive(Clone, Default)]
struct Bin {
    t: u64,
    /// Channel of the newest current slot, and the valid codes of it.
    ch: Option<Channel>,
    codes: Codes,
    floor: bool,
    /// Why a slot of it has no value.
    bad: Option<Cause>,
    volt: Option<(u64, f64)>,
    joined: bool,
}

#[derive(Default)]
pub struct Order {
    open: Option<Bin>,
    /// End of the newest slot.
    end: u64,
    /// Points that wait for the voltage after them.
    wait: VecDeque<Bin>,
    /// The newest valid voltage: middle of its slot, V.
    volt: Option<(u64, f64)>,
    v_bad: Option<Cause>,
    /// First point not given yet.
    pub next: Option<u64>,
}

impl Order {
    pub fn clear(&mut self) {
        *self = Self::default();
    }
}

impl Pairer {
    /// One slot that starts at `at`. Points that are complete go to `out`.
    pub(crate) fn slot(&mut self, at: u64, fl: u8, code: u16, out: &mut Vec<Point>) {
        let t = at / POINT;
        let joined = at == std::mem::replace(&mut self.order.end, at + 4);
        if self.order.next.is_some_and(|n| t < n) {
            return; // the rest of a point given before a hole
        }
        if self.order.open.as_ref().is_none_or(|b| b.t != t) {
            let from = self.order.open.as_ref().map(|b| b.t + 1).or(self.order.next).unwrap_or(t);
            self.close(out);
            // The clock ran on without samples.
            for k in from..t {
                self.order.open = Some(Bin { t: k, bad: Some(Cause::Skipped), ..Default::default() });
                self.close(out);
            }
            self.order.open = Some(Bin { t, joined, ..Default::default() });
        }
        let (ch, st) = (Channel::from_flag(fl), SampleState::from_flag(fl));
        let v = (ch == Channel::Volt && st == SampleState::Valid).then(|| self.reading(code));
        let end = self.end_code(ch, code);
        let o = &mut self.order;
        let b = o.open.as_mut().expect("opened above");
        match ch {
            Channel::Volt => match v {
                Some(v) => b.volt = Some((at + 2, v)),
                None => o.v_bad = Some(cause_of(st)),
            },
            Channel::Other(_) => b.bad = Some(b.bad.map_or(Cause::Unmeasured, |c| c.worse(Cause::Unmeasured))),
            _ => {
                if b.ch.is_some_and(|c| c != ch) && (st == SampleState::Valid || b.codes.is_empty()) {
                    b.codes.clear();
                    b.floor = false;
                    b.ch = Some(ch);
                }
                b.ch.get_or_insert(ch);
                if st != SampleState::Valid {
                    let c = cause_of(st);
                    b.bad = Some(b.bad.map_or(c, |x| x.worse(c)));
                } else {
                    b.codes.push(code, (at - t * POINT) as u8);
                    b.floor |= end;
                    if let Some(r) = range_of(ch) {
                        self.swap.reading(at, r, end);
                    }
                }
            }
        }
    }

    /// The open point has all its slots.
    fn close(&mut self, out: &mut Vec<Point>) {
        let Some(b) = self.order.open.take() else { return };
        self.order.next = Some(b.t + 1);
        let mut code = None;
        if let Some(range) = b.ch.and_then(range_of) {
            let none = self.conv.cal.no_current || b.floor;
            let raw = (!b.codes.is_empty() && !none).then(|| b.codes.mean(|c| c as f64));
            self.current(b.t, range, raw, raw.is_some() && (self.order.volt.is_some() || b.volt.is_some()));
            code = raw;
        }
        let new = b.volt;
        if let Some((_, v)) = new {
            self.voltage(b.t, v, code);
        }
        self.order.wait.push_back(b);
        if let Some(n) = new {
            self.give(Some(n), out);
            self.order.volt = new;
            self.order.v_bad = None;
        }
        // No voltage came: these have none.
        while let Some(b) = self.order.wait.front() {
            let mid = b.t * POINT + POINT / 2;
            if self.order.next.unwrap_or(0) * POINT < mid + LINE {
                break;
            }
            let b = self.order.wait.pop_front().expect("front");
            let v = self.order.volt.filter(|v| mid.abs_diff(v.0) <= NEAR).map(|v| v.1);
            self.done(b, v, out);
        }
    }

    /// The waiting points up to the reading `n`, or all of them when nothing follows.
    fn give(&mut self, n: Option<(u64, f64)>, out: &mut Vec<Point>) {
        while let Some(b) = self.order.wait.front() {
            let mid = b.t * POINT + POINT / 2;
            if n.is_some_and(|n| mid > n.0) {
                break;
            }
            let near = |v: Option<(u64, f64)>| v.filter(|v| mid.abs_diff(v.0) <= NEAR).map(|v| v.1);
            let v = match (self.order.volt, n) {
                (Some(a), Some(b)) if b.0 - a.0 <= LINE => Some(a.1 + (b.1 - a.1) * (mid.saturating_sub(a.0)) as f64 / (b.0 - a.0) as f64),
                (a, b) => near(a).or(near(b)),
            };
            let b = self.order.wait.pop_front().expect("front");
            self.done(b, v, out);
        }
    }

    /// Nothing follows: give what is there.
    pub(crate) fn settle(&mut self) {
        let mut held = std::mem::take(&mut self.held);
        self.close(&mut held);
        self.give(None, &mut held);
        self.held = held;
        self.order.volt = None;
    }

    fn done(&mut self, b: Bin, v: Option<f64>, out: &mut Vec<Point>) {
        let range = b.ch.and_then(range_of).unwrap_or(0);
        let (valid, none) = (!b.codes.is_empty(), self.conv.cal.no_current || b.floor);
        let ok = valid && !none && v.is_some();
        let volts = v.or(self.order.volt.map(|v| v.1)).unwrap_or(0.0);
        let amps = match b.ch {
            Some(ch) if ok => {
                let (mut a, n) = ([0.0; CODES], b.codes.n as usize);
                for (a, &c) in a.iter_mut().zip(&b.codes.c[..n]) {
                    *a = self.conv.amps(ch, c, volts).unwrap_or(0.0);
                }
                self.parts.0.push_back(Part { t: b.t, a, at: b.codes.at, n: b.codes.n, joined: b.joined });
                a[..n].iter().sum::<f64>() / n as f64
            }
            _ => 0.0,
        };
        let cause = if valid { self.order.v_bad.unwrap_or(Cause::Unmeasured) } else { b.bad.unwrap_or(Cause::Unmeasured) };
        let v_only = valid && none && v.is_some();
        self.skips = if ok || v_only { 0 } else { self.skips + 1 }; // below the range the sample is there (pair.rs)
        if v_only && !self.conv.cal.no_current {
            self.below.push(b.t);
        }
        let skip = !ok && !v_only && self.skips <= SKIP_MAX && cause != Cause::Lost;
        self.gap_points += (!ok && !skip) as u64;
        out.push(Point { t: b.t, amps, volts, range, ok, skip, v_only, cause, own: false, watts: 0.0 });
    }

    /// `n` slots of a frame, one after the other from `self.agg` on.
    pub(crate) fn slots(&mut self, f: &pa_proto::Frame<'_>, out: &mut Vec<Point>) {
        for k in 0..f.hdr.count as usize {
            self.agg += crate::pair::pause_before(&f.hdr, f.flags, k);
            self.slot(self.agg, f.flags[k], f.code(k), out);
            self.agg += Slot::of(&f.hdr).0;
        }
    }
}

fn range_of(ch: Channel) -> Option<u8> {
    match ch {
        Channel::Low => Some(0),
        Channel::Mid => Some(1),
        Channel::High => Some(2),
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use pa_proto::{encode_frame, Decoder, Header};

    const VOLT: [usize; 2] = [3, 7];
    fn code(v: f64) -> u16 {
        (v * 0.153976 / 2.5 * 65536.0).round() as u16
    }

    /// Slots of `f(time in us) -> (current code, volts)`; `pause` and `state` by slot number. Lost slots before each frame.
    fn read(frames: usize, n: usize, f: impl Fn(f64) -> (u16, f64), pause: impl Fn(usize) -> u8, state: impl Fn(usize) -> u8, lost: impl Fn(usize) -> u32) -> (Vec<Point>, u64) {
        let (mut d, mut p, mut out, mut us, mut k) = (Decoder::new(), Pairer::default(), Vec::new(), 0.0, 0);
        for q in 0..frames {
            let (mut c, mut fl) = (Vec::new(), Vec::new());
            us += lost(q) as f64;
            for _ in 0..n {
                let l = pause(k);
                us += l as f64;
                let volt = VOLT.contains(&(k % 10));
                let x = f(us);
                c.push(if volt { code(x.1) } else { x.0 });
                fl.push(if volt { 3 } else { 1 } | state(k) << 4 | (l & 6) << 5 | (l & 1) << 3);
                us += 1.0;
                k += 1;
            }
            d.feed(&encode_frame(&Header { seq: q as u32, first: (q * n) as u32, sps: 1_000_000, lost_gap: lost(q), ..Default::default() }, &c, &fl));
            p.push_frame(&d.next_frame().unwrap(), &mut out);
        }
        p.flush(&mut out);
        assert_eq!(p.position().1, (us * 4.0) as u64);
        (out, us as u64)
    }

    /// The unit's order, V every 4 us five times and every 6 us five times, from every place of it on. Samples after the voltage read
    /// high by their place: the mean of the points is the mean of the samples, and no point has more than its two.
    #[test]
    fn the_mean_of_the_points_is_the_mean_of_the_samples() {
        for from in 0..50usize {
            let (mut d, mut p, mut out, mut after, mut sum, mut num) = (Decoder::new(), Pairer::default(), Vec::new(), 0usize, 0.0, 0.0);
            for q in 0..20usize {
                let (mut c, mut fl) = (Vec::new(), Vec::new());
                for k in q * 2048..(q + 1) * 2048 {
                    let volt = FIVES.contains(&((k + from) % 50));
                    after = if volt { 0 } else { after + 1 };
                    let x = 30_000 + [0, 30, 0, 0, 25, 5][after.min(5)];
                    if !volt {
                        (sum, num) = (sum + x as f64, num + 1.0);
                    }
                    c.push(if volt { code(5.0) } else { x });
                    fl.push(if volt { 3 } else { 1 });
                }
                d.feed(&encode_frame(&Header { seq: q as u32, first: (q * 2048) as u32, sps: 1_000_000, ..Default::default() }, &c, &fl));
                p.push_frame(&d.next_frame().unwrap(), &mut out);
            }
            p.flush(&mut out);
            let at = |c: u16| p.conv.amps(Channel::Mid, c, 5.0).unwrap();
            let one = at(30_001) - at(30_000);
            assert!(out.iter().enumerate().all(|(k, q)| q.t == k as u64 && q.ok), "{from}");
            let m = out.iter().map(|q| q.amps).sum::<f64>() / out.len() as f64;
            let off = (m - at(30_000)) / one - (sum / num - 30_000.0);
            assert!(off.abs() < 0.05, "from {from}: {off:.3} codes");
        }
    }

    #[test]
    fn a_ramp_keeps_time_and_value_in_every_frame_length() {
        for n in [2048, 2047, 7, 10] {
            let (o, us) = read(40_000 / n, n, |t| (30_000 + (t / 10.0) as u16, 1.0 + t * 1e-5), |_| 0, |_| 0, |_| 0);
            assert!(o.iter().enumerate().all(|(k, q)| q.t == k as u64 && q.ok), "{n}");
            assert_eq!(o.len() as u64, (us - 1) * 2 / 5 + 1, "{n}");
            for q in &o[4..o.len() - 4] {
                let want = 1.0 + (q.t as f64 * 2.5 + 1.25) * 1e-5;
                assert!((q.volts - want).abs() < 2.6e-4, "{n} {} {want}", q.volts);
            }
        }
    }

    /// The clock runs on 1 to 6 us: the values stay where they were measured, the points in it are no lost ones.
    #[test]
    fn a_pause_takes_its_time() {
        for l in 1..=6u8 {
            let (o, us) = read(20, 2048, |t| (30_000, 1.0 + t * 1e-5), |k| if k % 97 == 50 { l } else { 0 }, |_| 0, |_| 0);
            assert!(o.windows(2).all(|w| w[1].t == w[0].t + 1), "{l}");
            assert!(o.last().unwrap().t.abs_diff(us * 2 / 5) <= 1);
            assert!(o.iter().all(|q| q.ok || q.skip), "{l}");
            for q in o[4..o.len() - 4].iter().filter(|q| q.ok) {
                assert!((q.volts - 1.0 - (q.t as f64 * 2.5 + 1.25) * 1e-5).abs() < 2.6e-4, "{l}");
            }
        }
    }

    /// 12 us: 7 on the sample, 5 on the next. Both samples lie behind the whole pause, at a frame's edge too.
    #[test]
    fn a_long_pause_is_split_over_two_samples() {
        for at in [500, 2046, 2047, 2048] {
            let (o, us) = read(3, 2048, |_| (30_000, 1.0), |k| if k == at { 7 } else if k == at + 1 { 5 } else { 0 }, |_| 0, |_| 0);
            assert_eq!(us, 3 * 2048 + 12);
            assert!(o.windows(2).all(|w| w[1].t == w[0].t + 1), "{at}");
        }
        use crate::pair::pause_before;
        let h = Header { sps: 1_000_000, ..Default::default() };
        let f = [0u8, 0xc8, 0x88, 0, 0x40]; // 7, 5, none, 2
        assert_eq!((0..5).map(|k| pause_before(&h, &f, k)).collect::<Vec<_>>(), [0, 48, 0, 0, 8]);
        let f = [0u8, 0xc8, 0xc8, 0x08];
        assert_eq!((0..4).map(|k| pause_before(&h, &f, k)).collect::<Vec<_>>(), [0, 60, 0, 0]);
    }

    #[test]
    fn one_valid_reading_is_enough_and_none_is_a_gap() {
        // One bad slot in 40: no gap.
        let (o, _) = read(10, 2048, |_| (30_000, 5.0), |_| 0, |k| if k % 40 == 11 { 2 } else { 0 }, |_| 0);
        assert!(o.iter().all(|q| q.ok || q.skip));
        assert!(o.iter().filter(|q| !q.ok).count() < 10);
        // 200 us without a valid one.
        let (o, _) = read(10, 2048, |_| (30_000, 5.0), |_| 0, |k| if (5000..5200).contains(&k) { 1 } else { 0 }, |_| 0);
        let bad: Vec<_> = o.iter().filter(|q| !q.ok).collect();
        assert!((78..=82).contains(&bad.len()), "{}", bad.len());
        assert!(bad.iter().all(|q| q.cause == Cause::Skipped));
    }

    #[test]
    fn lost_slots_are_lost_points_of_the_same_length() {
        for gap in [1, 3, 5, 777, 100_000, 3_000_000] {
            let (o, us) = read(6, 2048, |_| (30_000, 5.0), |_| 0, |_| 0, |q| if q == 3 { gap } else { 0 });
            assert!(o.windows(2).all(|w| w[1].t > w[0].t), "{gap}");
            assert!(o.last().unwrap().t.abs_diff(us * 2 / 5) <= 1, "{gap}");
            if gap < 400_000 {
                assert!(o.windows(2).all(|w| w[1].t == w[0].t + 1), "{gap}");
                let n = o.iter().filter(|q| q.cause == Cause::Lost && !q.ok).count() as i64;
                assert!((n - gap as i64 * 2 / 5).abs() <= 1, "{gap} {n}");
            }
        }
    }

    /// The converter's ripple at rest and while a load swings, 47 uF. The voltage comes 5 us apart, or five times 4
    /// and five times 6 us, so its readings meet all phases of the ripple. 4 and 6 in turns do not: 307 uA. Returns the largest error of the current, uA: one point, and 20 us.
    fn with_ripple(volt: &[usize], cycle: usize, swing: f64, ch: u8) -> (f64, f64) {
        let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
        (p.conv.cal.cap_f, p.conv.cal.slope) = (47e-6 * 1.056, true);
        let (mut r, mut ph) = (1u32, 0.0f64);
        let tau = std::f64::consts::TAU;
        for q in 0..400usize {
            let (mut c, mut fl) = (Vec::new(), Vec::new());
            for k in q * 2048..(q + 1) * 2048 {
                let us = k as f64 + 0.5;
                r = r.wrapping_mul(1664525).wrapping_add(1013904223);
                // 1.1 MHz, and up to 3 kHz off it, slowly.
                ph += tau * (1.1 + 3e-3 * (tau * us / 37e3).sin());
                let noise = ((r >> 16) as f64 / 65536.0 - 0.5) * 2e-3;
                let u = 5.0 + swing * (tau * us / 1000.0).sin() + 1.5e-3 * ph.sin() + noise;
                let v = volt.contains(&(k % cycle));
                c.push(if v { code(u) } else { 30_000 });
                fl.push(if v { 3 } else { ch });
            }
            d.feed(&encode_frame(&Header { seq: q as u32, first: (q * 2048) as u32, sps: 1_000_000, ..Default::default() }, &c, &fl));
            p.push_frame(&d.next_frame().unwrap(), &mut out);
        }
        p.flush(&mut out);
        let base = p.conv.amps(if ch == 1 { Channel::Mid } else { Channel::High }, 30_000, 5.0).unwrap();
        let o: Vec<f64> = out[20_000..out.len() - 4000].iter().map(|q| {
            assert!(q.ok);
            let us = q.t as f64 * 2.5 + 1.25;
            (q.amps - base + 47e-6 * swing * tau / 1e-3 * (tau * us / 1000.0).cos()) * 1e6
        }).collect();
        let top = |n: usize| o.chunks_exact(n).map(|c| (c.iter().sum::<f64>() / n as f64).abs()).fold(0.0, f64::max);
        (top(1), top(8))
    }
    const FIVES: [usize; 10] = [1, 5, 9, 13, 17, 21, 27, 33, 39, 45];

    #[test]
    fn the_ripple_makes_no_spikes_at_rest() {
        for (v, n) in [(&[0, 5][..], 10), (&FIVES[..], 50)] {
            let e = with_ripple(v, n, 0.0, 1);
            assert!(e.0 < 6.0, "{v:?} {e:?}");
        }
    }

    /// 50 mV at 1 kHz: 14.8 mA goes in and out of the capacitor.
    #[test]
    fn a_swing_is_followed_with_the_ripple_on_it() {
        for (v, n) in [(&[0, 5][..], 10), (&FIVES[..], 50)] {
            let e = with_ripple(v, n, 0.05, 2);
            assert!(e.1 < 2500.0, "{v:?} {e:?}");
        }
    }

    /// The set voltage stands still, MID: the current is what was measured, however OUT+ goes (owner 12-29).
    #[test]
    fn at_a_steady_voltage_mid_is_as_measured() {
        let e = with_ripple(&FIVES, 50, 0.05, 1);
        assert!((e.0 - 47e-6 * 0.05 * std::f64::consts::TAU / 1e-3 * 1e6).abs() < 60.0, "{e:?}");
    }
}
