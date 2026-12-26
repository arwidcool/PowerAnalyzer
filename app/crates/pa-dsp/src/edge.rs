//! The current of the capacitor on OUT+ right after a change to a coarser range, from the voltage samples alone.
//!
//! The shunt that goes out of the path carried up to 80 mV. That drop goes from the LDO's capacitor to the one on OUT+: up to
//! 200 mA into HIGH for 10 us, 37 mA into MID for 150 us. It flows through the shunt and is no current of the load. A load
//! step moves OUT+ as well, and what the capacitor gives then belongs to the load: the same C dV/dt puts it back.
//!
//! The voltage after the change is cut into lines and parabolas, as few as its noise allows. Into HIGH a jump with a known
//! time constant comes first, where the samples prove one. The measured current is not looked at.

use std::collections::VecDeque;

/// Points after a change that are done here: 400 us. Behind them `Slope` goes on.
const LEN: usize = 160;
/// Fewer points up to the next change: nothing is known of them.
const MIN: usize = 6;
/// Shortest parabola.
const MIN2: usize = 14;
/// Price of a piece of the voltage for each of its numbers, in squares of the noise.
const PRICE: f64 = 6.0;
/// The jump: time constant in points, the share of it that shows at once (ESR), the points it is fitted on.
struct Shape {
    tau: f64,
    esr: f64,
    fit: f64,
}
/// Fitted on 36 changes at 3 to 12 V with job 5 of HW-26 off, 12-25. With it the time constant was 1.3, the share 0.4.
const HIGH: Shape = Shape { tau: 2.2, esr: 0.2, fit: 12.0 };
/// 2.1 ohm and the two capacitors in series, 24 uF: 51 us.
const MID: Shape = Shape { tau: 20.0, esr: 0.04, fit: 40.0 };
/// Into MID: OUT+ is up by this at the first samples, V. A load leaves LOW at 0.4 mA and 80 mV: 7 to 14 mV. With no load it
/// was 5.3 mV at most in 823 changes, and the long lines of `Slope` are closer than what the noise lets a short one see.
const RISE: f64 = 6e-3;
/// The fit must be better by this with the jump than without, in squares of the noise.
const PROOF: f64 = 25.0;
/// Voltage samples kept: two frames and a little.
const VOLTS: usize = 2300;

struct Change {
    /// Last point with a value before, first one after.
    from: u64,
    to: u64,
    high: bool,
    /// The next change or hole.
    end: Option<u64>,
    /// dV/dt in V per point from `to` on.
    slope: Option<Vec<f64>>,
    /// The voltage proves the jump of a change into HIGH.
    jump: bool,
}

#[derive(Default)]
pub struct Edge {
    volts: VecDeque<(u64, f64)>,
    list: Vec<Change>,
}

impl Edge {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    /// A valid voltage sample. It is half a point later than the current of the same point.
    pub fn volt(&mut self, t: u64, v: f64) {
        if self.volts.len() == VOLTS {
            self.volts.pop_front();
        }
        self.volts.push_back((t, v));
    }

    /// A change of range between two points with a value.
    pub fn change(&mut self, from: u64, to: u64, coarser: bool, high: bool) {
        if let Some(c) = self.list.last_mut() {
            c.end.get_or_insert(from + 1);
        }
        if coarser {
            self.list.push(Change { from, to, high, end: None, slope: None, jump: false });
        }
    }

    /// Work out the changes up to point `last`. The voltage behind it must be here already. Gives their last point before and first one after.
    pub fn work(&mut self, last: u64) -> Vec<(u64, u64)> {
        let mut new = Vec::new();
        for c in self.list.iter_mut().filter(|c| c.slope.is_none() && c.to <= last) {
            let (s, jump) = slopes(&self.volts, c);
            c.jump = jump && c.high;
            if !s.is_empty() {
                new.push((c.from, c.to));
            }
            c.slope = Some(s);
        }
        new
    }

    /// Last points before the changes a load made. In the newest frame too: the line reaches into it.
    pub fn walls(&self) -> Vec<u64> {
        self.list.iter().filter(|c| loaded(&self.volts, c)).map(|c| c.from).collect()
    }

    /// Volts per point at point `t`, if a change was just before it. `proven`: only behind a proven jump into HIGH.
    pub fn at(&self, t: u64, proven: bool) -> Option<f64> {
        let c = self.list.iter().rev().find(|c| c.to <= t).filter(|c| c.jump || !proven)?;
        c.slope.as_ref()?.get((t - c.to) as usize).copied()
    }


    #[cfg(test)]
    pub fn kept(&self) -> usize {
        self.list.len()
    }

    /// Forget what lies before point `t`.
    pub fn drop_before(&mut self, t: u64) {
        self.list.retain(|c| c.to + LEN as u64 >= t);
    }
}

/// Volts per point of a jump of `j` that came `x` points before.
fn decay(j: f64, x: f64, h: &Shape) -> f64 {
    if x > 0.0 { j / h.tau * (-x / h.tau).exp() } else { 0.0 }
}

/// Least squares of `y` on a value and a slope, with `f` or without: sum of squares left, factor of `f`.
fn fit_jump(p: &[(f64, f64)], t0: f64, h: &Shape) -> (f64, f64) {
    // before the jump 0; after it J (1 - (1 - esr) e) + b x
    let (mut a, mut b, mut d, mut u, mut w, mut s) = (0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
    for &(t, y) in p {
        s += y * y;
        if t > t0 {
            let x = t - t0;
            let f = 1.0 - (1.0 - h.esr) * (-x / h.tau).exp();
            a += f * f;
            b += f * x;
            d += x * x;
            u += f * y;
            w += x * y;
        }
    }
    let det = a * d - b * b;
    if det <= 1e-9 {
        return (s, 0.0);
    }
    let (j, g) = ((u * d - w * b) / det, (w * a - u * b) / det);
    (s - j * u - g * w, j)
}

/// The load made this change, not a move of the output ahead: OUT+ tells. The unit goes to MID before a move, up to two
/// frames ahead of its mark, and leaves small moves unmarked.
fn loaded(volts: &VecDeque<(u64, f64)>, c: &Change) -> bool {
    if c.high {
        return true;
    }
    // In order of time: only the part asked for is read. Every change of a frame asks, with each of 2300 values looked at the
    // page fell behind a load that changes the range often.
    let mean = |from: u64, to: u64| {
        let i = volts.partition_point(|v| v.0 < from);
        let (s, n) = volts.range(i..).take_while(|v| v.0 < to).fold((0.0, 0), |(s, n), v| (s + v.1, n + 1));
        (s / n.max(1) as f64, n)
    };
    let (a, b) = (mean(c.to, c.to + 4), mean((c.from + 1).saturating_sub(26), c.from));
    a.1 >= 2 && b.1 >= 8 && a.0 - b.0 >= RISE
}

fn slopes(volts: &VecDeque<(u64, f64)>, c: &Change) -> (Vec<f64>, bool) {
    let end = c.end.unwrap_or(u64::MAX).min(c.to + LEN as u64);
    let mut before: Vec<f64> = volts.iter().filter(|v| v.0 + 26 > c.from && v.0 < c.from).map(|v| v.1).collect();
    if before.len() < 8 {
        return (Vec::new(), false);
    }
    let v0 = before.iter().sum::<f64>() / before.len() as f64;
    if !loaded(volts, c) {
        return (Vec::new(), false);
    }
    // Noise of one sample, from three in a row on a line.
    before = before.windows(3).map(|w| (w[0] - 2.0 * w[1] + w[2]).abs()).collect();
    let h = before.len() / 2;
    let noise = (*before.select_nth_unstable_by(h, f64::total_cmp).1 / 0.6745 / 6f64.sqrt()).max(3e-4);
    let mut y: Vec<(f64, f64)> = volts.iter().filter(|v| v.0 >= c.from && v.0 < end).map(|v| ((v.0 - c.from) as f64 + 0.5, v.1 - v0)).collect();
    let first = (c.to - c.from) as f64;
    let n = (end - c.to) as usize;
    let mut out = vec![0.0; n];
    let mut jump = false;
    let h = if c.high { &HIGH } else { &MID };
    {
        // Less the line from before the change: the output may be on its way.
        let g = line(volts, c.from);
        let p: Vec<(f64, f64)> = y.iter().take_while(|q| q.0 < first + h.fit).map(|q| (q.0, q.1 - g.0 - g.1 * q.0)).collect();
        let p = &p[..];
        // The best line without a jump: a kink at the best place.
        let flat = (0..=(first as usize)).map(|k| kink(p, k as f64)).fold(f64::MAX, f64::min);
        let (t_lo, t_hi) = if c.high { (first - 2.0, first - 0.2) } else { (0.0, first + 0.5) };
        let best = ((t_lo.max(0.0) * 20.0) as usize..=(t_hi.max(0.0) * 20.0) as usize).map(|k| k as f64 / 20.0).map(|t0| (fit_jump(p, t0, h), t0)).min_by(|a, b| a.0 .0.total_cmp(&b.0 .0));
        if let Some(((left, j), t0)) = best {
            if j > 0.0 && flat - left > PROOF * noise * noise {
                jump = true;
                for (k, o) in out.iter_mut().enumerate() {
                    let x = first + k as f64 - t0;
                    *o = decay(j, x, h);
                }
                for q in y.iter_mut().filter(|q| q.0 > t0) {
                    q.1 += j * (1.0 - h.esr) * (-(q.0 - t0) / h.tau).exp();
                }
            }
        }
    }
    y.retain(|q| q.0 > first);
    for q in y.iter_mut() {
        q.0 -= first;
    }
    if y.len() < MIN {
        return (out, jump);
    }
    let ends = pieces(&y, noise);
    for (k, p) in ends.iter().enumerate() {
        let to = ends.get(k + 1).map_or(n, |q| q.from.round() as usize).min(n);
        for q in (p.from.round() as usize).min(to)..to {
            out[q] += p.slope + p.bend * (q as f64 - p.mid);
        }
    }
    (out, jump)
}

/// A line or parabola of the voltage: where it starts, its middle, the slope there and how that changes.
struct Piece {
    from: f64,
    mid: f64,
    slope: f64,
    bend: f64,
}

/// Value, less the mean, and slope at point `from` of the line through the 25 samples before it.
fn line(volts: &VecDeque<(u64, f64)>, from: u64) -> (f64, f64) {
    let p: Vec<(f64, f64)> = volts.iter().filter(|v| v.0 + 26 > from && v.0 < from).map(|v| (v.0 as f64 - from as f64 + 0.5, v.1)).collect();
    let n = p.len() as f64;
    let (x, y) = (p.iter().map(|q| q.0).sum::<f64>() / n, p.iter().map(|q| q.1).sum::<f64>() / n);
    let g = p.iter().map(|q| (q.0 - x) * (q.1 - y)).sum::<f64>() / p.iter().map(|q| (q.0 - x) * (q.0 - x)).sum::<f64>().max(1.0);
    (-g * x, g)
}

/// Sum of squares left of 0 up to `t0` and a line from there on that starts at 0.
fn kink(p: &[(f64, f64)], t0: f64) -> f64 {
    let (mut s, mut a, mut b) = (0.0, 0.0, 0.0);
    for &(t, y) in p {
        let x = (t - t0).max(0.0);
        s += y * y;
        a += x * x;
        b += x * y;
    }
    s - if a > 0.0 { b * b / a } else { 0.0 }
}

/// The pieces that fit `y` best.
fn pieces(y: &[(f64, f64)], noise: f64) -> Vec<Piece> {
    let n = y.len();
    let mut sum = vec![[0.0f64; 9]; n + 1];
    for (k, &(x, v)) in y.iter().enumerate() {
        let a = [1.0, x, x * x, x * x * x, x * x * x * x, v, x * v, x * x * v, v * v];
        for q in 0..9 {
            sum[k + 1][q] = sum[k][q] + a[q];
        }
    }
    let var = noise * noise;
    // Cost up to a point; the piece before it: start, middle, slope there, change of the slope.
    let mut best = vec![(f64::MAX, 0usize, 0.0, 0.0, 0.0); n + 1];
    best[0].0 = 0.0;
    for e in MIN..=n {
        for s in 0..=e - MIN {
            if best[s].0 == f64::MAX {
                continue;
            }
            let d: [f64; 9] = std::array::from_fn(|q| sum[e][q] - sum[s][q]);
            let (m, c) = (d[0], d[1] / d[0]);
            let x2 = d[2] - c * c * m;
            let (t0, t1) = (d[5], d[6] - c * d[5]);
            let line = d[8] - t0 * t0 / m - t1 * t1 / x2;
            let cost = best[s].0 + line.max(0.0) / var + 2.0 * PRICE;
            if cost < best[e].0 {
                best[e] = (cost, s, c, t1 / x2, 0.0);
            }
            if e - s >= MIN2 {
                let x3 = d[3] - 3.0 * c * d[2] + 2.0 * c * c * c * m;
                let x4 = d[4] - 4.0 * c * d[3] + 6.0 * c * c * d[2] - 3.0 * c * c * c * c * m;
                let t2 = d[7] - 2.0 * c * d[6] + c * c * d[5];
                // x x without its value and its line
                let (l, r) = (x2 / m, x3 / x2);
                let (xx, xy) = (x4 - l * x2 - r * x3, t2 - l * t0 - r * t1);
                if xx > 1e-9 {
                    let k = xy / xx;
                    let cost = best[s].0 + (line - k * xy).max(0.0) / var + 3.0 * PRICE;
                    if cost < best[e].0 {
                        best[e] = (cost, s, c, t1 / x2 - k * r, 2.0 * k);
                    }
                }
            }
        }
    }
    let (mut e, mut all) = (n, Vec::new());
    while e > 0 {
        let (_, s, mid, slope, bend) = best[e];
        all.push(Piece { from: if s == 0 { 0.0 } else { y[s].0 }, mid, slope, bend });
        e = s;
    }
    all.reverse();
    all
}
