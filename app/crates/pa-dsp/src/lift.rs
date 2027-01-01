//! What the unit pushes into its own capacitor just ahead of a change from MID to LOW.
//!
//! LOW's shunt comes into the path and the LDO has to rise by its drop. The unit helps: from about 0.11 ms before the change it adds
//! a short wave to the set voltage, in proportion to the current (firmware board/LowLift.h). Until the shunt is in, that
//! drives up to 2.4 mA into the capacitor on OUT+, and a little less than before flows for the rest: no load. The size follows from
//! the MID current ahead of the wave and from OUT+ alone, so a load stays whole. Fitted on 281 changes of 12-27, 1 to 15 V; on
//! those left out of the fit the samples over 1 mA went from 12 a change to 0.3 [V] 26.1256.
//!
//! The unit does not always send the wave. It is only taken off where the samples show it, and the wave may lie up to 3 points
//! sooner or later: both are looked up in the samples, the size never is.

use crate::pair::Point;
use std::collections::VecDeque;

/// Points before the change that the shape covers.
const N: usize = 55;
/// OUT+ of the rows, V.
const AT: [f64; 5] = [1.0, 4.0, 8.0, 12.0, 15.0];
/// A per A of the level, and mA on top.
#[rustfmt::skip]
const BY: [[f64; N]; 5] = [
    [0.225, 0.503, 0.869, 1.319, 1.547, 1.702, 1.943, 2.034, 2.141, 2.153, 2.189, 2.287, 2.530, 2.564, 2.558, 2.550, 2.442, 2.448, 2.469, 2.500, 2.465, 2.527, 2.501, 2.574, 2.591, 2.654, 2.451, 0.942, -1.171, -1.262, -1.069, -0.974, -0.943, -0.946, -0.942, -0.936, -0.927, -0.913, -0.915, -0.894, -0.865, -0.838, -0.841, -0.847, -0.856, -0.858, -0.809, -0.810, -0.779, -0.788, -0.764, -0.776, -0.769, -0.765, -0.769],
    [0.237, 0.545, 0.919, 1.323, 1.442, 1.591, 1.741, 1.884, 1.959, 2.027, 2.100, 2.317, 2.554, 2.626, 2.714, 2.681, 2.673, 2.717, 2.758, 2.748, 2.743, 2.760, 2.763, 2.748, 2.709, 2.497, 1.237, -1.004, -1.744, -1.308, -1.057, -1.001, -0.984, -0.949, -0.960, -0.976, -0.953, -0.926, -0.927, -0.909, -0.911, -0.902, -0.888, -0.880, -0.870, -0.847, -0.855, -0.842, -0.830, -0.824, -0.812, -0.792, -0.792, -0.784, -0.774],
    [0.191, 0.415, 0.699, 1.080, 1.264, 1.474, 1.680, 1.882, 2.100, 2.198, 2.265, 2.526, 2.733, 2.792, 2.810, 2.845, 2.913, 3.004, 3.139, 3.200, 3.186, 3.177, 3.208, 3.226, 3.192, 2.856, 1.234, -1.664, -1.813, -1.206, -1.059, -0.962, -0.969, -0.988, -0.949, -0.936, -0.916, -0.951, -0.959, -0.920, -0.899, -0.875, -0.878, -0.860, -0.845, -0.855, -0.856, -0.814, -0.791, -0.773, -0.754, -0.757, -0.768, -0.750, -0.735],
    [0.365, 0.821, 1.416, 2.055, 2.211, 2.420, 2.653, 2.828, 2.890, 2.901, 2.987, 3.159, 3.344, 3.491, 3.589, 3.589, 3.605, 3.662, 3.652, 3.660, 3.683, 3.694, 3.673, 3.587, 3.395, 2.846, 1.169, -0.831, -1.202, -1.084, -1.010, -0.957, -0.914, -0.953, -0.960, -0.949, -0.928, -0.930, -0.898, -0.889, -0.881, -0.902, -0.869, -0.823, -0.814, -0.840, -0.812, -0.815, -0.810, -0.773, -0.768, -0.758, -0.750, -0.723, -0.720],
    [0.345, 0.632, 1.095, 1.644, 1.913, 2.142, 2.317, 2.334, 2.587, 2.724, 2.828, 3.023, 3.177, 3.344, 3.364, 3.541, 3.372, 3.242, 3.262, 3.076, 2.945, 3.046, 2.789, 2.478, 2.400, 2.047, 0.421, -1.565, -1.798, -1.124, -0.999, -1.053, -0.957, -0.957, -0.970, -0.945, -0.954, -0.888, -0.897, -0.923, -0.977, -0.925, -0.841, -0.859, -0.880, -0.810, -0.759, -0.801, -0.768, -0.845, -0.814, -0.766, -0.722, -0.642, -0.776],
];
#[rustfmt::skip]
const ON: [[f64; N]; 5] = [
    [0.014, 0.035, 0.056, 0.083, 0.077, 0.089, 0.073, 0.083, 0.070, 0.078, 0.064, 0.058, 0.091, 0.208, 0.331, 0.441, 0.582, 0.681, 0.780, 0.870, 0.952, 1.017, 1.085, 1.117, 1.149, 1.137, 1.072, 0.928, 0.698, 0.367, 0.226, 0.178, 0.161, 0.149, 0.141, 0.129, 0.112, 0.098, 0.093, 0.080, 0.070, 0.057, 0.051, 0.048, 0.046, 0.046, 0.030, 0.027, 0.019, 0.020, 0.013, 0.019, 0.014, 0.010, 0.010],
    [-0.032, -0.075, -0.126, -0.180, -0.191, -0.209, -0.228, -0.248, -0.259, -0.272, -0.287, -0.311, -0.302, -0.217, -0.132, 0.003, 0.122, 0.237, 0.343, 0.444, 0.529, 0.592, 0.643, 0.682, 0.708, 0.737, 0.894, 1.101, 0.913, 0.544, 0.382, 0.343, 0.324, 0.303, 0.296, 0.288, 0.268, 0.251, 0.240, 0.229, 0.221, 0.212, 0.201, 0.194, 0.188, 0.177, 0.176, 0.172, 0.165, 0.159, 0.152, 0.146, 0.148, 0.145, 0.142],
    [-0.017, -0.033, -0.048, -0.070, -0.096, -0.129, -0.158, -0.186, -0.233, -0.247, -0.258, -0.311, -0.281, -0.176, -0.050, 0.072, 0.180, 0.295, 0.366, 0.458, 0.557, 0.638, 0.684, 0.719, 0.751, 0.835, 1.173, 1.627, 1.039, 0.529, 0.411, 0.356, 0.347, 0.342, 0.315, 0.303, 0.282, 0.287, 0.287, 0.262, 0.248, 0.232, 0.226, 0.215, 0.203, 0.211, 0.207, 0.191, 0.184, 0.173, 0.163, 0.168, 0.173, 0.162, 0.155],
    [-0.076, -0.170, -0.301, -0.433, -0.457, -0.500, -0.557, -0.601, -0.612, -0.608, -0.623, -0.652, -0.649, -0.609, -0.530, -0.412, -0.282, -0.166, -0.028, 0.088, 0.192, 0.274, 0.345, 0.419, 0.510, 0.634, 0.888, 0.962, 0.663, 0.465, 0.395, 0.357, 0.331, 0.340, 0.330, 0.310, 0.294, 0.281, 0.259, 0.248, 0.244, 0.248, 0.237, 0.210, 0.203, 0.211, 0.197, 0.197, 0.190, 0.178, 0.181, 0.181, 0.168, 0.159, 0.160],
    [-0.088, -0.123, -0.224, -0.343, -0.426, -0.477, -0.509, -0.439, -0.515, -0.551, -0.591, -0.640, -0.637, -0.630, -0.517, -0.495, -0.269, -0.060, 0.061, 0.281, 0.447, 0.431, 0.636, 0.840, 0.885, 0.990, 1.347, 1.457, 1.051, 0.493, 0.385, 0.422, 0.365, 0.356, 0.345, 0.320, 0.310, 0.272, 0.279, 0.284, 0.305, 0.282, 0.232, 0.235, 0.239, 0.205, 0.178, 0.202, 0.179, 0.224, 0.220, 0.188, 0.155, 0.119, 0.203],
];
/// MID points for the level: from here to here before the change. All of them, and as steady as MID's noise.
const FROM: u64 = 170;
const TO: u64 = 80;
const STEADY: f64 = 0.10e-3;
/// Levels it was fitted on, A, and the least OUT+, V.
const LEVEL: std::ops::Range<f64> = -0.02e-3..0.70e-3;
const LEAST: f64 = 0.8;
/// Points sooner or later, in quarters.
const SHIFT: i32 = 12;
/// The samples must hold this share of the wave.
const SHOWN: std::ops::Range<f64> = 0.6..1.5;

struct Wave {
    t0: u64,
    /// A per point, from `t0 - N` on.
    amps: [f64; N],
}

#[derive(Default)]
pub struct Lift {
    /// MID, raw, A.
    mid: VecDeque<(u64, f64)>,
    volts: f64,
    list: Vec<Wave>,
}

impl Lift {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    pub fn volt(&mut self, v: f64) {
        self.volts = v;
    }

    /// Every current slot. `raw` in A, nominal scale, no value when the sample has none.
    pub fn current(&mut self, t: u64, range: u8, raw: Option<f64>) {
        match (range, raw) {
            (1, Some(x)) => {
                if self.mid.len() == FROM as usize + 20 {
                    self.mid.pop_front();
                }
                self.mid.push_back((t, x));
            }
            (0, Some(_)) => {
                if let Some(w) = self.wave() {
                    self.list.push(w);
                }
                self.mid.clear();
            }
            (2, _) => self.mid.clear(),
            _ => {}
        }
    }

    fn wave(&self) -> Option<Wave> {
        let t0 = self.mid.back()?.0 + 1;
        let near = |a: u64, b: u64| self.mid.iter().filter(move |m| t0 - m.0 <= a && t0 - m.0 > b).map(|m| m.1);
        let n = near(FROM, TO).count() as f64;
        if n < (FROM - TO) as f64 * 0.8 || self.volts < LEAST {
            return None;
        }
        let level = near(FROM, TO).sum::<f64>() / n;
        let sd = (near(FROM, TO).map(|x| (x - level).powi(2)).sum::<f64>() / n).sqrt();
        if !LEVEL.contains(&level) || sd > STEADY {
            return None;
        }
        let i = AT.iter().rposition(|v| *v <= self.volts).unwrap_or(0).min(AT.len() - 2);
        let u = ((self.volts - AT[i]) / (AT[i + 1] - AT[i])).clamp(0.0, 1.0);
        let row = |k: usize| {
            let one = |i: usize| BY[i][k] * level + ON[i][k] * 1e-3;
            one(i) * (1.0 - u) + one(i + 1) * u
        };
        // At `x` points from the start of the shape, moved by `s` quarters.
        let shape = |x: f64| {
            let k = x.floor();
            if !(0.0..(N - 1) as f64).contains(&x) { if x < 0.0 { 0.0 } else { row(N - 1) } } else { row(k as usize) * (1.0 - x + k) + row(k as usize + 1) * (x - k) }
        };
        let pts: Vec<(f64, f64)> = self.mid.iter().filter(|m| t0 - m.0 <= N as u64).map(|m| ((N as u64 - (t0 - m.0)) as f64, m.1 - level)).collect();
        if pts.len() < N * 4 / 5 {
            return None;
        }
        let left = |s: i32| pts.iter().map(|p| (p.1 - shape(p.0 - s as f64 / 4.0)).powi(2)).sum::<f64>();
        let s = (-SHIFT..=SHIFT).min_by(|a, b| left(*a).total_cmp(&left(*b)))?;
        let (mut xy, mut xx) = (0.0, 0.0);
        for p in &pts {
            let w = shape(p.0 - s as f64 / 4.0);
            xy += p.1 * w;
            xx += w * w;
        }
        if !SHOWN.contains(&(xy / xx.max(1e-12))) {
            return None;
        }
        Some(Wave { t0, amps: std::array::from_fn(|k| shape(k as f64 - s as f64 / 4.0)) })
    }

    #[cfg(test)]
    pub fn kept(&self) -> usize {
        self.list.len()
    }

    pub fn drop_before(&mut self, t: u64) {
        self.list.retain(|w| w.t0 > t);
    }

    /// Take it off the points.
    pub fn take_off(&mut self, pts: &mut [Point]) {
        let Some(first) = pts.first().map(|p| p.t) else { return };
        self.drop_before(first);
        for w in &self.list {
            let from = w.t0.saturating_sub(N as u64);
            for p in pts.iter_mut().filter(|p| p.ok && p.range == 1 && p.t >= from && p.t < w.t0) {
                p.amps -= w.amps[(p.t - from) as usize];
            }
        }
    }
}

/// MID's readings ahead of a change to LOW at 4 V, A.
#[cfg(test)]
pub fn example(level: f64) -> [f64; N] {
    std::array::from_fn(|k| level + BY[1][k] * level + ON[1][k] * 1e-3)
}

/// LOW near its upper end lifts the reading of OUT+, though OUT+ itself stands still: from this current on, A, by so much per A,
/// V, for OUT+ of `LEAN_AT`. 0.55 mA in LOW showed 11 mV too much at 12 V for 0.25 ms after a change into LOW, and the capacitor's share
/// of that was a spike of 4 mA. Measured on 1200 changes [V] 26.1256.
const LEAN_FROM: f64 = 0.46e-3;
const LEAN_AT: [f64; 6] = [8.0, 10.0, 11.0, 12.0, 13.0, 15.0];
const LEAN: [f64; 6] = [5.0, 90.0, 105.0, 130.0, 137.0, 66.0];

/// What `raw` in LOW adds to a reading of OUT+, V.
pub fn lean(raw: f64, v: f64) -> f64 {
    if raw <= LEAN_FROM || v <= LEAN_AT[0] {
        return 0.0;
    }
    let i = LEAN_AT.iter().rposition(|a| *a <= v).unwrap_or(0).min(LEAN_AT.len() - 2);
    let u = ((v - LEAN_AT[i]) / (LEAN_AT[i + 1] - LEAN_AT[i])).clamp(0.0, 1.0);
    (LEAN[i] * (1.0 - u) + LEAN[i + 1] * u) * (raw - LEAN_FROM)
}
