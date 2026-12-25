//! FFT of a real signal whose length is a product of 2, 4 and 5 times two, so a segment can be a round number of
//! seconds (4 s at 400 kSPS is 1 600 000 samples) and its lines fall on round frequencies. f64, std only.

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct C {
    pub re: f64,
    pub im: f64,
}

impl C {
    #[inline]
    fn add(self, o: C) -> C {
        C { re: self.re + o.re, im: self.im + o.im }
    }
    #[inline]
    fn sub(self, o: C) -> C {
        C { re: self.re - o.re, im: self.im - o.im }
    }
    #[inline]
    fn mul(self, o: C) -> C {
        C { re: self.re * o.re - self.im * o.im, im: self.re * o.im + self.im * o.re }
    }
    #[inline]
    fn scale(self, k: f64) -> C {
        C { re: self.re * k, im: self.im * k }
    }
    /// Times -i.
    #[inline]
    fn mi(self) -> C {
        C { re: self.im, im: -self.re }
    }
}

/// Plan for real segments of `n` samples.
pub struct RealFft {
    n: usize,
    factors: Vec<usize>,
    tw: Vec<C>,
    z: Vec<C>,
    out: Vec<C>,
}

fn factor(mut m: usize) -> Option<Vec<usize>> {
    let mut f = Vec::new();
    for p in [5, 4, 2] {
        while m.is_multiple_of(p) {
            f.push(p);
            m /= p;
        }
    }
    (m == 1).then_some(f)
}

impl RealFft {
    /// None when `n` is odd or has a prime factor other than 2 and 5.
    pub fn new(n: usize) -> Option<RealFft> {
        if n < 4 || !n.is_multiple_of(2) {
            return None;
        }
        let m = n / 2;
        let factors = factor(m)?;
        let tw = (0..m)
            .map(|k| {
                let (s, c) = (-2.0 * std::f64::consts::PI * k as f64 / m as f64).sin_cos();
                C { re: c, im: s }
            })
            .collect();
        Some(RealFft { n, factors, tw, z: vec![C::default(); m], out: vec![C::default(); m] })
    }

    /// |X[k]|^2 of lines 0 to `p.len() - 1` added into `p`. `x` holds n samples.
    pub fn add_power(&mut self, x: &[f64], p: &mut [f64]) {
        let m = self.n / 2;
        for (z, s) in self.z.iter_mut().zip(x.as_chunks::<2>().0) {
            *z = C { re: s[0], im: s[1] };
        }
        work(&mut self.out, &self.z, 0, 1, &self.factors, &self.tw);
        for (k, p) in p.iter_mut().enumerate().take(m + 1) {
            let a = self.out[k % m];
            let b = self.out[(m - k) % m];
            let e = C { re: (a.re + b.re) * 0.5, im: (a.im - b.im) * 0.5 };
            let o = C { re: (a.re - b.re) * 0.5, im: (a.im + b.im) * 0.5 };
            let (s, c) = (-2.0 * std::f64::consts::PI * k as f64 / self.n as f64).sin_cos();
            let v = e.add(o.mi().mul(C { re: c, im: s }));
            *p += v.re * v.re + v.im * v.im;
        }
    }
}

/// Decimation in time, one factor per level.
fn work(out: &mut [C], z: &[C], at: usize, stride: usize, f: &[usize], tw: &[C]) {
    let Some((&p, rest)) = f.split_first() else {
        out[0] = z[at];
        return;
    };
    let m = out.len() / p;
    for (i, o) in out.chunks_exact_mut(m).enumerate() {
        work(o, z, at + i * stride, stride * p, rest, tw);
    }
    match p {
        2 => {
            let (a, b) = out.split_at_mut(m);
            for k in 0..m {
                let t = b[k].mul(tw[k * stride]);
                b[k] = a[k].sub(t);
                a[k] = a[k].add(t);
            }
        }
        4 => {
            for k in 0..m {
                let a = out[k];
                let b = out[k + m].mul(tw[k * stride]);
                let c = out[k + 2 * m].mul(tw[2 * k * stride]);
                let d = out[k + 3 * m].mul(tw[3 * k * stride]);
                let (s0, s1, s2, s3) = (a.add(c), a.sub(c), b.add(d), b.sub(d).mi());
                out[k] = s0.add(s2);
                out[k + m] = s1.add(s3);
                out[k + 2 * m] = s0.sub(s2);
                out[k + 3 * m] = s1.sub(s3);
            }
        }
        _ => {
            let (s1, c1) = (2.0 * std::f64::consts::PI / 5.0).sin_cos();
            let (s2, c2) = (4.0 * std::f64::consts::PI / 5.0).sin_cos();
            for k in 0..m {
                let a = out[k];
                let b = out[k + m].mul(tw[k * stride]);
                let c = out[k + 2 * m].mul(tw[2 * k * stride]);
                let d = out[k + 3 * m].mul(tw[3 * k * stride]);
                let e = out[k + 4 * m].mul(tw[4 * k * stride]);
                let (p1, m1, p2, m2) = (b.add(e), b.sub(e), c.add(d), c.sub(d));
                let u = a.add(p1.scale(c1)).add(p2.scale(c2));
                let w = a.add(p1.scale(c2)).add(p2.scale(c1));
                let x = m1.scale(s1).add(m2.scale(s2)).mi();
                let y = m1.scale(s2).sub(m2.scale(s1)).mi();
                out[k] = a.add(p1).add(p2);
                out[k + m] = u.add(x);
                out[k + 4 * m] = u.sub(x);
                out[k + 2 * m] = w.add(y);
                out[k + 3 * m] = w.sub(y);
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Against the plain sum of the definition, for lengths that use every butterfly.
    #[test]
    fn matches_the_definition() {
        for n in [4usize, 10, 16, 40, 50, 80, 200, 500, 640] {
            let x: Vec<f64> = (0..n).map(|k| ((k * k * 7 + 3 * k) % 23) as f64 - 9.0).collect();
            let mut p = vec![0.0; n / 2 + 1];
            RealFft::new(n).unwrap().add_power(&x, &mut p);
            for (k, got) in p.iter().enumerate() {
                let (mut re, mut im) = (0.0, 0.0);
                for (j, v) in x.iter().enumerate() {
                    let a = -2.0 * std::f64::consts::PI * ((j * k) % n) as f64 / n as f64;
                    re += v * a.cos();
                    im += v * a.sin();
                }
                let want = re * re + im * im;
                assert!((got - want).abs() < 1e-7 * (1.0 + want), "n {n} line {k}: {got} {want}");
            }
        }
        assert!(RealFft::new(14).is_none());
    }
}
