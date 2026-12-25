//! Running statistics over valid points: count, mean, min, max, sd (Welford), rms. Gaps are counted apart.
//! Means are compensated sums (Neumaier) divided by the count, so a long run does not drift.

/// Neumaier compensated sum: the rounding error of every add is carried, not lost.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Sum {
    s: f64,
    c: f64,
}

impl Sum {
    #[inline]
    pub fn add(&mut self, x: f64) {
        let t = self.s + x;
        self.c += if self.s.abs() >= x.abs() { (self.s - t) + x } else { (x - t) + self.s };
        self.s = t;
    }
    #[inline]
    pub fn get(&self) -> f64 {
        self.s + self.c
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Stats {
    pub n: u64,
    pub gaps: u64,
    mean: f64,
    sum: Sum,
    m2: f64,
    sumsq: f64,
    pub min: f64,
    pub max: f64,
}

impl Stats {
    pub fn push(&mut self, x: f64, ok: bool) {
        if !ok {
            self.gaps += 1;
            return;
        }
        if self.n == 0 {
            self.min = x;
            self.max = x;
        }
        self.n += 1;
        let d = x - self.mean;
        self.mean += d / self.n as f64;
        self.m2 += d * (x - self.mean);
        self.sumsq += x * x;
        self.sum.add(x);
        self.min = self.min.min(x);
        self.max = self.max.max(x);
    }
    /// Exact mean: compensated sum over the valid points / their count (0 when none).
    pub fn mean(&self) -> f64 {
        if self.n == 0 { 0.0 } else { self.sum.get() / self.n as f64 }
    }
    pub fn sd(&self) -> f64 {
        if self.n < 2 { 0.0 } else { (self.m2 / (self.n - 1) as f64).sqrt() }
    }
    pub fn rms(&self) -> f64 {
        if self.n == 0 { 0.0 } else { (self.sumsq / self.n as f64).sqrt() }
    }
    pub fn pk_pk(&self) -> f64 {
        self.max - self.min
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn basic() {
        let mut s = Stats::default();
        for x in [2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0] {
            s.push(x, true);
        }
        s.push(100.0, false);
        assert_eq!(s.mean(), 5.0);
        assert!((s.sd() - 2.138089935).abs() < 1e-6);
        assert_eq!((s.min, s.max, s.gaps), (2.0, 9.0, 1));
    }

    #[test]
    fn power_stats_exact_and_edge_cases() {
        // Mean power from per-sample v*i, with gaps counted apart.
        let (mut sv, mut si, mut sp) = (Stats::default(), Stats::default(), Stats::default());
        let pts: Vec<(f64, f64, bool)> = (0..1000).map(|k| (3.0 + (k as f64 * 0.37).sin(), 0.01 * (1.0 + (k as f64 * 0.37).sin()), k % 97 != 0)).collect();
        let (mut n, mut tot) = (0usize, 0.0);
        for &(v, i, ok) in &pts {
            sv.push(v, ok);
            si.push(i, ok);
            sp.push(v * i, ok);
            if ok {
                n += 1;
                tot += v * i;
            }
        }
        assert_eq!((sp.n as usize, sp.gaps), (n, 11));
        let want = tot / n as f64;
        assert!(((sp.mean() - want) / want).abs() < 1e-12);
        assert!(((sp.mean() - sv.mean() * si.mean()) / want).abs() > 1e-3); // product of means is wrong
        // One sample and empty.
        let mut s = Stats::default();
        assert_eq!((s.mean(), s.n), (0.0, 0));
        s.push(2.5, true);
        assert_eq!((s.mean(), s.sd(), s.min, s.max), (2.5, 0.0, 2.5, 2.5));
        // Long sum stays exact: 1e6 x 0.1.
        let mut s = Stats::default();
        for _ in 0..1_000_000 {
            s.push(0.1, true);
        }
        assert!((s.mean() - 0.1).abs() < 1e-16);
    }
}
