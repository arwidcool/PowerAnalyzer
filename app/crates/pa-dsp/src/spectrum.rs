//! Averaged spectrum of raw samples: half overlapped segments, RMS per line. A segment never holds a gap: a lost sample
//! empties the buffer and the next segment starts after it. A single sample the unit did not measure is filled with the
//! middle of its two neighbours and counted: the unit leaves one out about every 10 ms, which would end every segment.

use crate::fft::RealFft;

/// Sums of cosines: w = c0 - c1 cos x + c2 cos 2x - ...  0 Hann, 1 flat top, 2 Blackman-Harris, 3 none. The same numbers
/// are in ui/src/state/specmath.ts.
pub const WINDOWS: [&[f64]; 4] = [
    &[0.5, 0.5],
    &[0.21557895, 0.41663158, 0.277263158, 0.083578947, 0.006947368],
    &[0.35875, 0.48829, 0.14128, 0.01168],
    &[1.0],
];

/// Which figure of a line over the segments.
#[derive(Clone, Copy, PartialEq)]
pub enum Hold {
    Mean,
    Highest,
    Lowest,
}

pub struct Spectrum {
    len: usize,
    fft: RealFft,
    win: Vec<f64>,
    buf: Vec<f64>,
    x: Vec<f64>,
    /// Power per line: the sum of the segments, or the highest or lowest of them.
    pw: Vec<f64>,
    one: Vec<f64>,
    hold: Hold,
    /// Sum of the window, and the width in lines of the noise a line collects.
    sum: f64,
    pub noise: f64,
    pub segments: u32,
    /// Samples that went into a segment, each counted once.
    pub used: u64,
    /// Samples at the front of the buffer already counted in `used`.
    kept: usize,
    /// Samples filled in the segments, each counted once, and those in the buffer not counted yet.
    pub filled: u64,
    fresh: u64,
    /// The sample before the next one is missing.
    missing: bool,
}

impl Spectrum {
    /// Segments of `len` samples, lines 0 to `lines - 1`. None when the length cannot be transformed.
    pub fn new(len: usize, lines: usize, window: usize, hold: Hold) -> Option<Spectrum> {
        let c = WINDOWS.get(window)?;
        let x = |k: usize| 2.0 * std::f64::consts::PI * k as f64 / len as f64;
        let win: Vec<f64> = (0..len)
            .map(|k| c.iter().enumerate().map(|(m, a)| if m % 2 == 0 { *a } else { -a } * (m as f64 * x(k)).cos()).sum())
            .collect();
        let sum: f64 = win.iter().sum();
        let lines = lines.min(len / 2 + 1);
        Some(Spectrum {
            sum,
            noise: len as f64 * win.iter().map(|w| w * w).sum::<f64>() / (sum * sum),
            one: vec![0.0; if hold == Hold::Mean { 0 } else { lines }],
            hold,
            len,
            fft: RealFft::new(len)?,
            win,
            buf: Vec::with_capacity(len),
            x: vec![0.0; len],
            pw: vec![0.0; lines],
            segments: 0,
            used: 0,
            kept: 0,
            filled: 0,
            fresh: 0,
            missing: false,
        })
    }

    #[inline]
    pub fn push(&mut self, v: f64) {
        if std::mem::take(&mut self.missing) {
            if let Some(a) = self.buf.last() {
                let m = 0.5 * (a + v);
                self.fresh += 1;
                self.add(m);
            }
        }
        self.add(v);
    }

    #[inline]
    fn add(&mut self, v: f64) {
        self.buf.push(v);
        if self.buf.len() == self.len {
            self.segment();
        }
    }

    pub fn gap(&mut self) {
        self.buf.clear();
        self.kept = 0;
        self.fresh = 0;
        self.missing = false;
    }

    /// One sample was not measured. A second one in a row is a gap.
    pub fn miss(&mut self) {
        if self.missing {
            self.gap();
        } else {
            self.missing = !self.buf.is_empty();
        }
    }

    fn segment(&mut self) {
        let n = self.len;
        // The mean is taken out first, so its leakage does not hide the lowest lines.
        let mean = self.buf.iter().sum::<f64>() / n as f64;
        for ((x, b), w) in self.x.iter_mut().zip(&self.buf).zip(&self.win) {
            *x = (b - mean) * w;
        }
        if self.hold == Hold::Mean {
            self.fft.add_power(&self.x, &mut self.pw);
        } else {
            self.one.fill(0.0);
            self.fft.add_power(&self.x, &mut self.one);
            for (p, o) in self.pw.iter_mut().zip(&self.one) {
                let more = if self.hold == Hold::Highest { *o > *p } else { *o < *p };
                if self.segments == 0 || more {
                    *p = *o;
                }
            }
        }
        self.segments += 1;
        self.filled += std::mem::take(&mut self.fresh);
        self.used += (n - self.kept) as u64;
        self.buf.copy_within(n / 2.., 0);
        self.buf.truncate(n / 2);
        self.kept = n / 2;
    }

    /// RMS per line into `out`. A sine on a line reads its RMS value.
    pub fn rms(&self, out: &mut [f64]) -> usize {
        let of = if self.hold == Hold::Mean { self.segments.max(1) } else { 1 };
        let k = 2.0 / (self.sum * self.sum) / of as f64;
        let mut n = 0;
        for (o, p) in out.iter_mut().zip(&self.pw) {
            *o = (p * k).sqrt();
            n += 1;
        }
        n
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::f64::consts::PI;

    #[test]
    fn sine_on_a_line_and_parseval() {
        let n = 8000;
        let mut s = Spectrum::new(n, n / 2 + 1, 0, Hold::Mean).unwrap();
        for k in 0..3 * n {
            s.push(5.0 + 2.0 * (2.0 * PI * 40.0 * k as f64 / n as f64 + 0.3).sin());
        }
        let mut o = vec![0.0; n / 2 + 1];
        s.rms(&mut o);
        assert_eq!(s.segments, 5);
        assert_eq!(s.used, 3 * n as u64);
        assert!((o[40] - 2.0f64.sqrt()).abs() < 1e-9);
        assert!((o[41] - 0.5 * 2.0f64.sqrt()).abs() < 1e-9);
        assert!(o[43] < 1e-9 && o[0] < 1e-9);
        // The noise bandwidth of a Hann window is 1.5 lines: sum of squares / 1.5 is the variance, 2 here.
        let sum: f64 = o.iter().map(|x| x * x).sum();
        assert!((sum / 1.5 - 2.0).abs() < 1e-9);
    }

    /// A sine of 2 V amplitude on a line reads 1.4142 V RMS with every window. Half a line off, each window loses what the
    /// books give for it: 1.42, 0.01, 0.83 and 3.92 dB. The noise width: 1.5, 3.77, 2.0 and 1 lines.
    #[test]
    fn windows() {
        let n = 8000;
        for (w, loss, noise) in [(0, 1.42, 1.5), (1, 0.01, 3.77), (2, 0.83, 2.0), (3, 3.92, 1.0)] {
            for off in [0.0, 0.5] {
                let mut s = Spectrum::new(n, n / 2 + 1, w, Hold::Mean).unwrap();
                for k in 0..3 * n {
                    s.push(1.0 + 2.0 * (2.0 * PI * (400.0 + off) * k as f64 / n as f64 + 0.3).sin());
                }
                let mut o = vec![0.0; n / 2 + 1];
                s.rms(&mut o);
                let db = 20.0 * (2.0f64.sqrt() / o[400]).log10();
                assert!((db - if off > 0.0 { loss } else { 0.0 }).abs() < 0.006, "window {w} off {off}: {db} dB");
                assert!((s.noise - noise).abs() < 0.006, "window {w}: {}", s.noise);
                // the lines over the noise width hold the variance
                let sum: f64 = o.iter().map(|x| x * x).sum();
                assert!((sum / s.noise - 2.0).abs() < 2e-3, "window {w} {}", sum / s.noise);
            }
        }
    }

    #[test]
    fn highest_and_lowest_segment() {
        let n = 1000;
        for (h, amp) in [(Hold::Highest, 3.0), (Hold::Lowest, 1.0)] {
            let mut s = Spectrum::new(n, n / 2 + 1, 0, h).unwrap();
            for k in 0..6 * n {
                let a = [1.0, 3.0, 2.0][k / (2 * n)];
                s.push(a * (2.0 * PI * 50.0 * k as f64 / n as f64).sin());
            }
            let mut o = vec![0.0; n / 2 + 1];
            s.rms(&mut o);
            assert!((o[50] - amp / 2.0f64.sqrt()).abs() < 1e-9);
        }
    }

    /// One sample in 4,000 missing: a sine keeps its height, and nothing else shows over 0.01 % of it.
    #[test]
    fn a_single_missing_sample_is_filled_two_are_a_gap() {
        let n = 40_000;
        let mut s = Spectrum::new(n, n / 2 + 1, 2, Hold::Mean).unwrap();
        for k in 0..2 * n {
            if k % 4000 == 2015 {
                s.miss();
            } else {
                s.push((2.0 * PI * 100.0 * k as f64 / n as f64).sin());
            }
        }
        assert_eq!((s.segments, s.filled), (3, 20));
        let mut o = vec![0.0; n / 2 + 1];
        s.rms(&mut o);
        assert!((o[100] * 2.0f64.sqrt() - 1.0).abs() < 1e-6, "{}", o[100]);
        assert!(o.iter().enumerate().all(|(k, x)| k.abs_diff(100) < 5 || *x < 1e-4));
        s.miss();
        s.miss();
        (0..n - 1).for_each(|_| s.push(0.0));
        assert_eq!((s.segments, s.filled), (3, 20));
    }

    #[test]
    fn no_segment_across_a_gap() {
        let mut s = Spectrum::new(100, 51, 0, Hold::Mean).unwrap();
        for k in 0..99 {
            s.push(k as f64);
        }
        s.gap();
        for k in 0..99 {
            s.push(k as f64);
        }
        assert_eq!(s.segments, 0);
        s.push(1.0);
        assert_eq!(s.segments, 1);
    }
}
