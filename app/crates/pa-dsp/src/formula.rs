//! Formulas over the raw samples of current, voltage, power and time. The app's parser (ui state/formula.ts) checks
//! the text and its units and hands over a list of steps for a stack; this runs it over every sample.
//!
//! A step with memory (integral, derivative, filter, sliding window) starts afresh after a gap and gives no value
//! until it holds enough samples. The integral keeps its sum over a gap: lost samples add nothing and are counted.
//!
//! A short pause of the unit is no gap (pair.rs). Its slots are time: a window goes on over them with the samples it has,
//! the integral adds their fill, and they give no value of their own.

use crate::stats::Sum;
use std::collections::VecDeque;

pub const BLOCK: usize = 256;

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Win {
    Rms,
    Mean,
    Min,
    Max,
}

enum Step {
    Const(f64),
    I,
    V,
    P,
    /// Current and power right under an integral, with the pauses in them (`Run::ic`).
    Ic,
    Pc,
    T,
    Add,
    Sub,
    Mul,
    Div,
    Pow,
    Min,
    Max,
    Neg,
    Abs,
    Sqrt,
    Log10,
    Integral(Sum),
    /// `late`: slots of a pause since the last sample.
    Deriv { last: f64, skip: u64, late: u32 },
    Low { k: f64, y: f64, skip: u64, late: i32 },
    Slide(Box<Slide>),
}

/// Slots in a row. Where `quiet` is set the unit paused: the numbers are the fill.
#[derive(Clone, Copy)]
pub struct Run<'a> {
    pub i: &'a [f64],
    pub v: &'a [f64],
    pub p: &'a [f64],
    /// Current and power for charge and energy. As `i` and `p` for samples. A row that holds a pause has its fill here too.
    pub ic: &'a [f64],
    pub pc: &'a [f64],
    pub quiet: &'a [bool],
}

struct Slide {
    kind: Win,
    n: usize,
    skip: u64,
    ring: Vec<f64>,
    at: usize,
    sum: Sum,
    /// Samples in the window without a value.
    bad: usize,
    /// Slots of pauses in the window, and the result before one.
    holes: VecDeque<u64>,
    out: f64,
    /// For min and max: sample number and value, best first.
    best: VecDeque<(u64, f64)>,
}

impl Slide {
    fn reset(&mut self) {
        self.ring.clear();
        self.at = 0;
        self.sum = Sum::default();
        self.bad = 0;
        self.holes.clear();
        self.out = f64::NAN;
        self.best.clear();
    }

    /// Slot `r` of a pause: the window moves on, the result stays.
    fn pause(&mut self, r: u64) -> f64 {
        if !matches!(self.kind, Win::Min | Win::Max) {
            self.put(r, 0.0);
            self.holes.push_back(r);
        }
        self.out
    }

    fn put(&mut self, r: u64, v: f64) {
        while self.holes.front().is_some_and(|h| h + self.n as u64 <= r) {
            self.holes.pop_front();
        }
        if self.ring.len() < self.n {
            self.ring.push(v);
        } else {
            let old = std::mem::replace(&mut self.ring[self.at], v);
            self.at = (self.at + 1) % self.n;
            if old.is_finite() { self.sum.add(-old) } else { self.bad -= 1 }
        }
        if v.is_finite() { self.sum.add(v) } else { self.bad += 1 }
    }

    fn push(&mut self, r: u64, x: f64) -> f64 {
        self.out = self.next(r, x);
        self.out
    }

    fn next(&mut self, r: u64, x: f64) -> f64 {
        if matches!(self.kind, Win::Min | Win::Max) {
            while self.best.front().is_some_and(|b| b.0 + self.n as u64 <= r) {
                self.best.pop_front();
            }
            let worse = |b: f64| if self.kind == Win::Min { b >= x } else { b <= x };
            if x.is_finite() {
                while self.best.back().is_some_and(|b| worse(b.1)) {
                    self.best.pop_back();
                }
                self.best.push_back((r, x));
            }
            return self.best.front().map_or(f64::NAN, |b| b.1);
        }
        self.put(r, if self.kind == Win::Rms { x * x } else { x });
        if self.bad > 0 {
            return f64::NAN;
        }
        let m = self.sum.get() / (self.ring.len() - self.holes.len()) as f64;
        // Rounding can leave a sum of squares a hair under zero.
        if self.kind == Win::Rms { m.max(0.0).sqrt() } else { m }
    }
}

/// One formula with its result: min and max per plot column and figures over the span.
pub struct Trace {
    steps: Vec<Step>,
    stack: Vec<[f64; BLOCK]>,
    /// Samples after a gap before the result has a value.
    pub warm: u64,
    dt: f64,
    /// It holds an integral: a pause at the end counts in the last value.
    whole: bool,
    /// Slots since the last gap, from the first sample on.
    r: u64,
    pub mn: Vec<f64>,
    pub mx: Vec<f64>,
    pub n: u64,
    /// Samples where the formula has no value, such as a division by zero.
    pub bad: u64,
    pub last: f64,
    pub last_k: i64,
    pub min: f64,
    pub max: f64,
    sum: Sum,
}

impl Trace {
    /// `prog`: step numbers, each constant, filter and window with its value behind it. `dt`: seconds per sample.
    pub fn new(prog: &[f64], cols: usize, dt: f64) -> Option<Trace> {
        let mut steps = Vec::new();
        let mut warm: Vec<u64> = Vec::new();
        let mut deep = 0;
        let mut it = prog.iter().copied();
        while let Some(op) = it.next() {
            let op = op as u32;
            let leaf = op <= 4;
            let two = (10..=14).contains(&op) || op == 35 || op == 36;
            let (w, step) = if leaf {
                let s = match op {
                    0 => Step::Const(it.next()?),
                    1 => Step::I,
                    2 => Step::V,
                    3 => Step::P,
                    _ => Step::T,
                };
                (0, s)
            } else if two {
                let b = warm.pop()?;
                let a = warm.pop()?;
                let s = match op {
                    10 => Step::Add,
                    11 => Step::Sub,
                    12 => Step::Mul,
                    13 => Step::Div,
                    14 => Step::Pow,
                    35 => Step::Min,
                    _ => Step::Max,
                };
                (a.max(b), s)
            } else {
                let a = warm.pop()?;
                match op {
                    15 => (a, Step::Neg),
                    20 => (a, Step::Abs),
                    21 => (a, Step::Sqrt),
                    22 => (a, Step::Log10),
                    30 => {
                        if let Some(s @ (Step::I | Step::P)) = steps.last_mut() {
                            *s = if matches!(s, Step::I) { Step::Ic } else { Step::Pc };
                        }
                        (a, Step::Integral(Sum::default()))
                    }
                    31 => (a + 1, Step::Deriv { last: 0.0, skip: a, late: 0 }),
                    32 => {
                        // One pole, 3 dB down at exactly the frequency given.
                        let f = it.next()? * dt;
                        // Above half the rate the cosine is that of a lower frequency.
                        if !(f < 0.5) {
                            return None;
                        }
                        let c = (2.0 * std::f64::consts::PI * f).cos();
                        let k = c - 1.0 + (c * c - 4.0 * c + 3.0).sqrt();
                        if !(k > 0.0 && k < 1.0) {
                            return None;
                        }
                        // Five time constants: under 1 % of the start is left.
                        (a + (5.0 / -(1.0 - k).ln()).ceil() as u64, Step::Low { k, y: 0.0, skip: a, late: 0 })
                    }
                    33 | 34 | 37 | 38 => {
                        let n = (it.next()? / dt).round();
                        if !(1.0..=4.2e6).contains(&n) {
                            return None;
                        }
                        let kind = match op {
                            33 => Win::Rms,
                            34 => Win::Mean,
                            37 => Win::Min,
                            _ => Win::Max,
                        };
                        let s = Slide { kind, n: n as usize, skip: a, ring: Vec::new(), at: 0, sum: Sum::default(), bad: 0, holes: VecDeque::new(), out: f64::NAN, best: VecDeque::new() };
                        (a + n as u64 - 1, Step::Slide(Box::new(s)))
                    }
                    _ => return None,
                }
            };
            warm.push(w);
            deep = deep.max(warm.len());
            steps.push(step);
        }
        if warm.len() != 1 {
            return None;
        }
        let whole = steps.iter().any(|s| matches!(s, Step::Integral(_)));
        Some(Trace {
            whole, steps, stack: vec![[0.0; BLOCK]; deep], warm: warm[0], dt, r: 0,
            mn: vec![f64::NAN; cols], mx: vec![f64::NAN; cols], n: 0, bad: 0,
            last: f64::NAN, last_k: i64::MIN, min: f64::INFINITY, max: f64::NEG_INFINITY, sum: Sum::default(),
        })
    }

    pub fn mean(&self) -> f64 {
        if self.n == 0 { f64::NAN } else { self.sum.get() / self.n as f64 }
    }

    /// A gap: everything with memory starts afresh, the integral keeps its sum.
    pub fn gap(&mut self) {
        self.r = 0;
        for s in &mut self.steps {
            if let Step::Slide(w) = s {
                w.reset();
            }
        }
    }

    /// Slots `k0..` in a row without a gap, at most BLOCK. The span shown is `lo..hi`; earlier ones only fill the memory.
    pub fn block(&mut self, k0: i64, x: Run<'_>, lo: i64, hi: i64) {
        let (n, r0, dt, quiet) = (x.i.len(), self.r, self.dt, x.quiet);
        // A pause before the first sample after a gap: nothing with memory has begun.
        let lead = if r0 == 0 { quiet.iter().take_while(|q| **q).count() } else { 0 };
        let slot = |j: usize| (j >= lead).then(|| r0 + (j - lead) as u64);
        let mut top = 0;
        for s in &mut self.steps {
            match s {
                Step::Const(c) => {
                    self.stack[top][..n].fill(*c);
                    top += 1;
                }
                Step::I | Step::V | Step::P | Step::Ic | Step::Pc => {
                    let from = match s {
                        Step::I => x.i,
                        Step::V => x.v,
                        Step::Ic => x.ic,
                        Step::Pc => x.pc,
                        _ => x.p,
                    };
                    self.stack[top][..n].copy_from_slice(from);
                    top += 1;
                }
                Step::T => {
                    for (j, o) in self.stack[top][..n].iter_mut().enumerate() {
                        *o = (k0 + j as i64 - lo) as f64 * dt;
                    }
                    top += 1;
                }
                Step::Add | Step::Sub | Step::Mul | Step::Div | Step::Pow | Step::Min | Step::Max => {
                    top -= 1;
                    let (a, b) = self.stack.split_at_mut(top);
                    let (a, b) = (&mut a[top - 1][..n], &b[0][..n]);
                    let f: fn(f64, f64) -> f64 = match s {
                        Step::Add => |x, y| x + y,
                        Step::Sub => |x, y| x - y,
                        Step::Mul => |x, y| x * y,
                        Step::Div => |x, y| x / y,
                        Step::Pow => f64::powf,
                        // Unlike f64::min, no value in stays no value out.
                        Step::Min => |x, y| if x.is_nan() || y.is_nan() { f64::NAN } else { x.min(y) },
                        _ => |x, y| if x.is_nan() || y.is_nan() { f64::NAN } else { x.max(y) },
                    };
                    for (x, y) in a.iter_mut().zip(b) {
                        *x = f(*x, *y);
                    }
                }
                Step::Neg | Step::Abs | Step::Sqrt | Step::Log10 => {
                    let f: fn(f64) -> f64 = match s {
                        Step::Neg => |x| -x,
                        Step::Abs => f64::abs,
                        Step::Sqrt => f64::sqrt,
                        _ => f64::log10,
                    };
                    for x in &mut self.stack[top - 1][..n] {
                        *x = f(*x);
                    }
                }
                Step::Integral(sum) => {
                    for (j, x) in self.stack[top - 1][..n].iter_mut().enumerate() {
                        if k0 + (j as i64) < lo {
                            *x = 0.0;
                            continue;
                        }
                        if !quiet[j] || x.is_finite() {
                            sum.add(*x * dt);
                        }
                        *x = sum.get();
                    }
                }
                Step::Deriv { last, skip, late } => {
                    for (j, x) in self.stack[top - 1][..n].iter_mut().enumerate() {
                        let Some(r) = slot(j).filter(|_| !quiet[j]) else {
                            *late += 1;
                            *x = 0.0;
                            continue;
                        };
                        // Over a pause: the slope between the samples beside it.
                        let d = if r > *skip { (*x - *last) / (dt * (1 + *late) as f64) } else { 0.0 };
                        (*last, *late) = (*x, 0);
                        *x = d;
                    }
                }
                Step::Low { k, y, skip, late } => {
                    for (j, x) in self.stack[top - 1][..n].iter_mut().enumerate() {
                        let Some(r) = slot(j).filter(|_| !quiet[j]) else {
                            *late += 1;
                            *x = *y;
                            continue;
                        };
                        if r <= *skip {
                            *y = *x;
                        } else {
                            let k = if *late > 0 { 1.0 - (1.0 - *k).powi(1 + *late) } else { *k };
                            *y += k * (*x - *y);
                        }
                        *late = 0;
                        *x = *y;
                    }
                }
                Step::Slide(w) => {
                    for (j, x) in self.stack[top - 1][..n].iter_mut().enumerate() {
                        *x = match slot(j) {
                            Some(r) if r >= w.skip => if quiet[j] { w.pause(r) } else { w.push(r, *x) },
                            _ => 0.0,
                        };
                    }
                }
            }
        }
        self.r += (n - lead) as u64;
        let (cols, span) = (self.mn.len(), (hi - lo) as f64);
        for (j, &x) in self.stack[0][..n].iter().enumerate() {
            let k = k0 + j as i64;
            if k < lo || k >= hi || slot(j).is_none_or(|r| r < self.warm) {
                continue;
            }
            if quiet[j] {
                // No sample, no value. What an integral took in stays in it.
                if self.whole && self.n > 0 && x.is_finite() {
                    self.last = x;
                }
                continue;
            }
            if !x.is_finite() {
                self.bad += 1;
                continue;
            }
            self.n += 1;
            self.sum.add(x);
            self.last = x;
            self.last_k = k;
            self.min = self.min.min(x);
            self.max = self.max.max(x);
            let c = (((k - lo) as f64 * cols as f64 / span) as usize).min(cols.saturating_sub(1));
            if let (Some(a), Some(b)) = (self.mn.get_mut(c), self.mx.get_mut(c)) {
                *a = a.min(x);
                *b = b.max(x);
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const NO: [bool; BLOCK] = [false; BLOCK];
    fn all<'a>(i: &'a [f64], v: &'a [f64], p: &'a [f64], quiet: &'a [bool]) -> Run<'a> {
        Run { i, v, p, ic: i, pc: p, quiet }
    }

    fn run(prog: &[f64], x: &[f64], dt: f64, lo: i64) -> Trace {
        let mut t = Trace::new(prog, x.len() - lo as usize, dt).unwrap();
        let one = vec![2.0; x.len()];
        for (b, c) in x.chunks(BLOCK).enumerate() {
            let p: Vec<f64> = c.iter().map(|x| x * 2.0).collect();
            t.block((b * BLOCK) as i64, all(c, &one[..c.len()], &p, &NO[..c.len()]), lo, x.len() as i64);
        }
        t
    }

    #[test]
    fn windows_match_plain_sums() {
        let x: Vec<f64> = (0..1500).map(|k| ((k * 37) % 101) as f64 - 40.0 + if k % 400 == 0 { 1e6 } else { 0.0 }).collect();
        let n = 300;
        for (op, f) in [
            (33.0, (|w: &[f64]| (w.iter().map(|x| x * x).sum::<f64>() / w.len() as f64).sqrt()) as fn(&[f64]) -> f64),
            (34.0, |w| w.iter().sum::<f64>() / w.len() as f64),
            (37.0, |w| w.iter().copied().fold(f64::INFINITY, f64::min)),
            (38.0, |w| w.iter().copied().fold(f64::NEG_INFINITY, f64::max)),
        ] {
            let t = run(&[1.0, op, n as f64 * 0.5], &x, 0.5, 0);
            assert!(t.mx[n - 2].is_nan());
            for k in n - 1..x.len() {
                let want = f(&x[k + 1 - n..=k]);
                assert!((t.mx[k] - want).abs() < 1e-6 * (1.0 + want.abs()), "{op} at {k}: {} {want}", t.mx[k]);
            }
        }
    }

    #[test]
    fn integral_derivative_and_power() {
        let x: Vec<f64> = (0..1000).map(|k| k as f64).collect();
        let t = run(&[1.0, 30.0], &x, 0.1, 0);
        assert!((t.last - 0.1 * 999.0 * 500.0).abs() < 1e-6);
        let t = run(&[1.0, 31.0], &x, 0.1, 0);
        assert!(t.mn[0].is_nan() && (t.min - 10.0).abs() < 1e-9 && (t.max - 10.0).abs() < 1e-9);
        // P = 2 * I, over V = 2, minus I: zero everywhere
        let t = run(&[3.0, 2.0, 13.0, 1.0, 11.0], &x, 0.1, 0);
        assert!(t.min == 0.0 && t.max == 0.0 && t.n == 1000);
        // the integral starts at the left edge of what is shown
        let t = run(&[1.0, 30.0], &[1.0; 100], 1.0, 40);
        assert_eq!(t.last, 60.0);
    }

    /// 3 dB down at the frequency given, from the size of a sine that went through.
    #[test]
    fn lowpass_corner() {
        let (dt, f) = (1.0 / 400_000.0, 20_000.0);
        let x: Vec<f64> = (0..40_000).map(|k| (2.0 * std::f64::consts::PI * f * k as f64 * dt).sin()).collect();
        let t = run(&[1.0, 32.0, f, 33.0, 0.01], &x, dt, 0);
        assert!((t.last - 0.5).abs() < 1e-4, "{}", t.last); // 1/sqrt 2 of an RMS of 1/sqrt 2
    }

    #[test]
    fn gaps_restart_and_bad_values_count() {
        let mut t = Trace::new(&[1.0, 34.0, 10.0], 40, 1.0).unwrap();
        let ones = [1.0; 20];
        t.block(0, all(&ones, &ones, &ones, &NO[..20]), 0, 40);
        t.gap();
        t.block(21, all(&ones[..19], &ones[..19], &ones[..19], &NO[..19]), 0, 40);
        assert_eq!(t.n, 11 + 10);
        let mut t = Trace::new(&[2.0, 1.0, 13.0], 4, 1.0).unwrap();
        t.block(0, all(&[1.0, 0.0, 2.0, 0.0], &[1.0; 4], &[0.0; 4], &NO[..4]), 0, 4);
        assert_eq!((t.n, t.bad), (2, 2));
        assert!(Trace::new(&[1.0, 10.0], 4, 1.0).is_none());
    }

    /// Pauses in every window, one of them longer than the shortest window, against plain sums over the samples there are.
    #[test]
    fn windows_go_on_over_a_pause() {
        let n = 2000;
        let quiet: Vec<bool> = (0..n).map(|k| k < 3 || k % 37 == 5 || (700..740).contains(&k)).collect();
        // the fill is far off: a window that took it would show
        let x: Vec<f64> = (0..n).map(|k| if quiet[k] { 1e9 } else { ((k * 37) % 101) as f64 - 40.0 }).collect();
        for w in [10usize, 300] {
            for (op, f) in [
                (33.0, (|w: &[f64]| (w.iter().map(|x| x * x).sum::<f64>() / w.len() as f64).sqrt()) as fn(&[f64]) -> f64),
                (34.0, |w| w.iter().sum::<f64>() / w.len() as f64),
                (37.0, |w| w.iter().copied().fold(f64::INFINITY, f64::min)),
                (38.0, |w| w.iter().copied().fold(f64::NEG_INFINITY, f64::max)),
            ] {
                let mut t = Trace::new(&[1.0, op, w as f64], n, 1.0).unwrap();
                for b in (0..n).step_by(BLOCK) {
                    let e = (b + BLOCK).min(n);
                    t.block(b as i64, all(&x[b..e], &x[b..e], &x[b..e], &quiet[b..e]), 0, n as i64);
                }
                assert!(t.mx[w + 1].is_nan(), "starts with the first sample");
                for k in w + 2..n {
                    if quiet[k] {
                        assert!(t.mx[k].is_nan(), "no value in a pause");
                        continue;
                    }
                    let have: Vec<f64> = (k + 1 - w..=k).filter(|j| !quiet[*j]).map(|j| x[j]).collect();
                    let want = f(&have);
                    assert!((t.mx[k] - want).abs() < 1e-6 * (1.0 + want.abs()), "{op} of {w} at {k}: {} {want}", t.mx[k]);
                }
                assert_eq!((t.n, t.bad), ((w + 2..n).filter(|k| !quiet[*k]).count() as u64, 0));
            }
        }
    }

    /// A ramp with a pause: the slope is right after it, the integral has the fill, also at the very end.
    #[test]
    fn integral_and_derivative_over_a_pause() {
        let x: Vec<f64> = (0..100).map(|k| k as f64).collect();
        let quiet: Vec<bool> = (0..100).map(|k| (40..44).contains(&k) || k >= 98).collect();
        let go = |prog: &[f64]| {
            let mut t = Trace::new(prog, 100, 0.1).unwrap();
            t.block(0, all(&x, &x, &x, &quiet), 0, 100);
            t
        };
        let t = go(&[1.0, 31.0]);
        assert!((t.min - 10.0).abs() < 1e-9 && (t.max - 10.0).abs() < 1e-9 && t.n == 93);
        let t = go(&[1.0, 30.0]);
        assert!((t.last - 495.0).abs() < 1e-9 && t.last_k == 97, "{}", t.last);
        assert_eq!(go(&[1.0]).last, 97.0);
        // a low pass of a constant stays there
        let ones = [2.0; 100];
        let mut t = Trace::new(&[1.0, 32.0, 1.0], 100, 0.1).unwrap();
        t.block(0, all(&ones, &ones, &ones, &quiet), 0, 100);
        assert!((t.last - 2.0).abs() < 1e-12);
    }
}
