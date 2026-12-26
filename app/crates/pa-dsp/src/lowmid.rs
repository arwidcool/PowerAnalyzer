//! The spike when LOW changes to MID while LOW was steady, from a table.
//!
//! LOW's shunt goes out of the path, so its voltage drop charges the capacitor on OUT+: how much follows from the LOW
//! current before the change alone. The table is that shape, fitted on 186 changes of 12 raw records, each record scored
//! with a table made without it: mean rms of the first 60 us 1646 -> 252 uA, no change worse. Where `kick` proves its
//! own shape, that one is used. The amount never looks at the MID reading, so a load stays whole. LOW not steady: a load
//! made the change, and nothing is taken off.
//!
//! From 5 to 25 uA in LOW another table, by OUT+: newer firmware changes over there.

use crate::pair::Point;
use std::collections::VecDeque;
use std::ops::Range;

/// Points out of LOW until the table starts, and its length: 50 us. MID is on its floor after it, the shape unknown.
const FIRST: u64 = 2;
const N: usize = 20;
/// LOW samples this near the change give the current, and must lie within STEADY uA.
const LAST: u64 = 6;
const STEADY: f64 = 4.0;
/// Raw LOW current of each row, uA.
const LOW: [f64; 12] = [0., 18., 50., 80., 105., 150., 200., 250., 300., 350., 400., 475.];
/// Points without a value between LOW and MID, at most. After more the table is off in time: of 224 changes in 22
/// records 4 of 203 got a higher peak up to here, 50 of 81 beyond.
const DEAD: u64 = 8;
/// LOW must have lasted this long, points: 0.1 ms. At the end of a voltage ramp it comes for a few samples between two
/// stretches of MID, far from settled, and the table made 24 of 2370 changes worse.
const HELD: u64 = 40;
/// uA per point of 2.5 us.
#[rustfmt::skip]
const UA: [[f64; N]; 12] = [
    [-1399., -1332., -1191., -1060., -891., -945., -1052., -1050., -989., -908., -787., -709., -647., -590., -524., -457., -410., -370., -314., -277.],
    [498., 221., 47., -104., -249., -347., -418., -476., -524., -561., -600., -614., -614., -600., -600., -577., -585., -578., -550., -514.],
    [2622., 2134., 1903., 1524., 1259., 1051., 741., 485., 332., 23., -138., -415., -505., -699., -785., -959., -1077., -1196., -1171., -1097.],
    [5084., 4467., 3935., 3468., 3011., 2569., 2155., 1773., 1385., 1032., 701., 390., 88., -210., -469., -691., -924., -1122., -1275., -1351.],
    [7134., 6379., 5690., 5048., 4435., 3867., 3331., 2834., 2325., 1875., 1463., 1053., 651., 318., -17., -326., -612., -847., -1047., -1204.],
    [10012., 8927., 7970., 7162., 6476., 5763., 4950., 4232., 3615., 2989., 2380., 1929., 1477., 915., 418., 158., -189., -503., -776., -967.],
    [13945., 11460., 10557., 9671., 8939., 8162., 7393., 6666., 5979., 5408., 4792., 4293., 3790., 3244., 2788., 2354., 1928., 1468., 1098., 760.],
    [18137., 14825., 13796., 12799., 11926., 11039., 10156., 9377., 8544., 7869., 7098., 6506., 5946., 5273., 4718., 4209., 3708., 3167., 2721., 2300.],
    [22711., 18933., 17687., 16526., 15438., 14409., 13386., 12599., 11544., 10722., 9780., 9064., 8390., 7589., 6928., 6316., 5736., 5131., 4617., 4118.],
    [27546., 23865., 22357., 20945., 19612., 18380., 17167., 16344., 15042., 14043., 12936., 12059., 11222., 10300., 9517., 8770., 8092., 7417., 6817., 6237.],
    [32480., 29476., 27678., 25988., 24395., 22926., 21493., 20409., 18966., 17775., 16532., 15468., 14436., 13406., 12482., 11579., 10770., 9989., 9262., 8606.],
    [34123., 32031., 30095., 28318., 26618., 25013., 23460., 22011., 20638., 19379., 18135., 16980., 15750., 14794., 13735., 12755., 11860., 10938., 10277., 10121.],
];

/// Firmware from 12-24 on goes to MID at 10 to 20 uA in LOW: there the shape depends on OUT+ too. Its length in points, the
/// raw LOW currents it holds for, uA, and the one it was measured at. Fitted on 78 changes of one record. Not ahead of a rise:
/// its ramp starts inside the shape, sooner or later.
const NEAR_N: usize = 30;
const NEAR: Range<f64> = 5.0..25.0;
const NEAR_LOW: f64 = 19.4;
/// OUT+ of each row, V. Lower down MID is on its floor.
const NEAR_V: [f64; 3] = [3., 7., 12.];
const NEAR_MIN: f64 = 2.0;
/// A rise: 0.5 to 1 ms after the change OUT+ is up by this, V. 9 to 13 mV in 112 rises, 0.6 at most in 161 falls.
const RISE: f64 = 4e-3;
const RISE_AT: Range<u64> = 200..400;
/// Voltage readings before the change that give the level.
const LEVEL: usize = 80;
/// uA per point, and uA per uA in LOW: the answer `kick` found.
#[rustfmt::skip]
const NEAR_UA: [[f64; NEAR_N]; 3] = [
    [599., 377., 112., -46., -184., -272., -391., -448., -517., -581., -590., -638., -634., -632., -650., -647., -645., -589., -604., -570., -541., -514., -502., -466., -459., -367., -399., -357., -320., -328.],
    [592., 292., 80., -133., -245., -398., -503., -591., -712., -788., -812., -858., -893., -894., -919., -778., -887., -797., -750., -716., -668., -689., -617., -611., -522., -475., -412., -355., -322., -271.],
    [717., 362., 83., -143., -327., -480., -640., -760., -887., -1007., -1058., -1153., -1188., -1122., -1238., -1202., -1188., -1230., -1115., -1056., -842., -734., -577., -464., -435., -360., -231., -120., -8., 58.],
];
#[rustfmt::skip]
const NEAR_B: [f64; NEAR_N] = [
    71., 67., 63., 56., 50., 45., 36., 31., 26., 20., 15., 10., 5., 1., -3., -7., -10., -12., -12., -11., -9., -7., -6., -5., -4., -3., -3., -2., -2., -1.,
];

struct Change {
    t0: u64,
    low: f64,
    /// OUT+ before it, V, where the shape may depend on it, then sum and count of the readings in `RISE_AT`.
    volts: Option<f64>,
    after: (f64, u32),
    /// Set with the first points it is taken off.
    near: Option<bool>,
    /// MID ended here.
    stop: Option<u64>,
}

#[derive(Default)]
pub struct LowMid {
    low: Vec<(u64, f64)>,
    list: Vec<Change>,
    /// First slot out of LOW, and the first value in it.
    out: Option<u64>,
    came: Option<u64>,
    /// The newest voltages.
    volts: VecDeque<f64>,
}

impl LowMid {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    pub fn volt(&mut self, t: u64, v: f64) {
        if self.volts.len() == LEVEL {
            self.volts.pop_front();
        }
        self.volts.push_back(v);
        for c in self.list.iter_mut().filter(|c| t >= c.t0 && RISE_AT.contains(&(t - c.t0))) {
            c.after = (c.after.0 + v, c.after.1 + 1);
        }
    }

    /// Every current slot. `raw` in uA, nominal scale, no value when the sample has none.
    pub fn current(&mut self, t: u64, range: u8, raw: Option<f64>) {
        if range == 0 {
            self.out = None;
            if let Some(x) = raw {
                self.stop(t);
                self.low.retain(|l| l.0 + LAST >= t);
                self.low.push((t, x));
                self.came.get_or_insert(t);
            }
            return;
        }
        let t0 = *self.out.get_or_insert(t);
        if raw.is_none() {
            return;
        }
        if range != 1 {
            self.stop(t);
        } else {
            self.low.retain(|l| l.0 + LAST >= t0);
            let (lo, hi) = self.low.iter().fold((f64::MAX, f64::MIN), |(a, b), l| (a.min(l.1), b.max(l.1)));
            let soon = self.low.last().is_some_and(|l| t - l.0 <= DEAD + 1);
            let held = self.came.is_some_and(|c| t0 - c >= HELD);
            if soon && held && hi - lo <= STEADY {
                let low = self.low.iter().map(|l| l.1).sum::<f64>() / self.low.len() as f64;
                let level = self.volts.iter().sum::<f64>() / self.volts.len().max(1) as f64;
                let volts = (NEAR.contains(&low) && level >= NEAR_MIN).then_some(level);
                self.list.push(Change { t0, low: low.clamp(LOW[0], LOW[LOW.len() - 1]), volts, after: (0.0, 0), near: None, stop: None });
            }
        }
        self.low.clear();
        self.came = None;
    }

    fn stop(&mut self, t: u64) {
        if let Some(c) = self.list.last_mut() {
            c.stop.get_or_insert(t);
        }
    }

    /// Take it off the points. `kick`: the times where the other shape is off already.
    pub fn take_off(&mut self, pts: &mut [Point], kick: &Range<u64>) {
        self.list.retain(|c| c.t0 >= kick.end || c.end() <= kick.start);
        let last = pts.last().map_or(0, |p| p.t);
        for c in self.list.iter_mut().filter(|c| c.t0 <= last) {
            let rises = |v: f64| c.after.1 > 0 && c.after.0 / c.after.1 as f64 - v > RISE;
            c.near = c.near.or(Some(c.volts.is_some_and(|v| !rises(v))));
        }
        for c in &self.list {
            if let Some(v) = c.volts.filter(|_| c.near == Some(true)) {
                let i = (v > NEAR_V[1]) as usize;
                let u = ((v - NEAR_V[i]) / (NEAR_V[i + 1] - NEAR_V[i])).clamp(0.0, 1.0);
                for p in pts.iter_mut().filter(|p| p.ok && p.range == 1 && c.has(p.t)) {
                    let k = (p.t - c.t0 - FIRST) as usize;
                    p.amps -= (NEAR_UA[i][k] * (1.0 - u) + NEAR_UA[i + 1][k] * u + NEAR_B[k] * (c.low - NEAR_LOW)) * 1e-6;
                }
                continue;
            }
            let i = LOW.iter().rposition(|l| *l <= c.low).unwrap_or(0).min(LOW.len() - 2);
            let u = (c.low - LOW[i]) / (LOW[i + 1] - LOW[i]);
            for p in pts.iter_mut().filter(|p| p.ok && p.range == 1 && c.has(p.t)) {
                let k = (p.t - c.t0 - FIRST) as usize;
                p.amps -= (UA[i][k] * (1.0 - u) + UA[i + 1][k] * u) * 1e-6;
            }
        }
    }

    /// The table stands for this point: the slope of OUT+ shows the same charge.
    pub fn has(&self, t: u64) -> bool {
        self.list.iter().any(|c| c.has(t))
    }

    pub fn drop_before(&mut self, t: u64) {
        self.list.retain(|c| c.end() >= t);
    }
}

impl Change {
    /// First point behind the shape.
    fn end(&self) -> u64 {
        self.t0 + FIRST + if self.near == Some(true) { NEAR_N } else { N } as u64
    }

    fn has(&self, t: u64) -> bool {
        t >= self.t0 + FIRST && t < self.end() && self.stop.is_none_or(|s| t < s)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// `low` in LOW, the change at 200, back at `back`. Returns what was taken off each point of 1 mA plus `load`.
    fn run(low: impl Fn(u64) -> f64, load: f64, back: u64) -> Vec<f64> {
        let (mut k, mut p) = (LowMid::default(), Vec::new());
        for t in 0..400u64 {
            let r = (200..back).contains(&t) as u8;
            k.current(t, r, Some(low(t)));
            p.push(Point { t, amps: load, volts: 5.0, range: r, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        }
        let (a, b) = p.split_at_mut(207); // in two parts, as frames come
        k.take_off(a, &(0..0));
        k.take_off(b, &(0..0));
        p.iter().map(|p| load - p.amps).collect()
    }

    /// A load of 5 or 20 mA comes out whole: the same is taken off as without it.
    #[test]
    fn a_load_stays_whole() {
        let none = run(|_| 105.0, 0.0, 400);
        assert!((none[202] - UA[4][0] * 1e-6).abs() < 1e-12 && none[201] == 0.0 && none[222] == 0.0);
        for load in [5e-3, 20e-3] {
            assert!(run(|_| 105.0, load, 400).iter().zip(&none).all(|(a, b)| (a - b).abs() < 1e-12));
        }
    }

    #[test]
    fn nothing_without_a_steady_low_and_nothing_after_mid() {
        assert!(run(|t| if t > 197 { 112.0 } else { 105.0 }, 5e-3, 400).iter().all(|x| *x == 0.0), "a load made the change");
        let b = run(|_| 105.0, 0.0, 210);
        assert!(b[209] != 0.0 && b[210..].iter().all(|x| *x == 0.0));
    }

    #[test]
    fn a_short_visit_to_low_is_not_a_steady_low() {
        for (n, want) in [(10, false), (39, false), (41, true)] {
            let mut k = LowMid::default();
            (0..100).for_each(|t| k.current(t, 1, Some(1000.0)));
            (100..100 + n).for_each(|t| k.current(t, 0, Some(105.0)));
            (100 + n..200).for_each(|t| k.current(t, 1, Some(1000.0)));
            assert_eq!(k.has(100 + n + FIRST), want, "{n}");
        }
    }

    /// 19 uA in LOW, as the newer firmware changes over: the shape of OUT+ at 3, 7 and 12 V, and a load on top stays whole.
    #[test]
    fn a_change_at_a_low_current_has_its_own_shape() {
        for (v, row) in NEAR_V.iter().zip(&NEAR_UA) {
            for (load, rise) in [(0.0, 0.0), (5e-3, 0.0), (0.0, 9e-3)] {
                let (mut k, mut p) = (LowMid::default(), Vec::new());
                for t in 0..700u64 {
                    k.volt(t, *v + if t >= 300 { rise } else { 0.0 });
                    k.current(t, (t >= 200) as u8, Some(NEAR_LOW));
                    p.push(Point { t, amps: load, volts: *v, range: (t >= 200) as u8, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
                }
                k.take_off(&mut p, &(0..0));
                for q in &p {
                    let at = q.t.checked_sub(200 + FIRST).map(|i| i as usize);
                    if rise > 0.0 {
                        assert!(at.is_some_and(|i| i < N) == (q.amps != 0.0), "the other table");
                        continue;
                    }
                    let want = at.and_then(|i| row.get(i)).map_or(0.0, |x| x * 1e-6);
                    assert!((load - q.amps - want).abs() < 1e-12, "{v} V, {}", q.t);
                }
            }
        }
    }

    #[test]
    fn the_proven_shape_goes_first() {
        let mut k = LowMid::default();
        for t in 0..300u64 {
            k.current(t, (t >= 200) as u8, Some(60.0));
        }
        k.take_off(&mut [], &(202..222));
        assert!(!k.has(205));
    }
}
