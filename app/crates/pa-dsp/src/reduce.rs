//! Rate reduction with averaging, separately for the live view and for recording (owner 12-20).
//! Off: every Nth point. Mean: block mean. Min/max: block min and max (spikes stay visible).
//! A block with any gap is passed on with its gap count, never as a clean value.
//! Every block also carries its exact mean power (the mean of v*i per raw sample, never mean V times mean I), the
//! power min and max, and `ok`, the count of valid samples behind it: blocks combine exactly by weighting with `ok`.

use crate::pair::{Cause, Point};
use crate::stats::Sum;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AvgMode {
    Off,
    Mean,
    MinMax,
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Block {
    pub t: u64,
    pub amps: f64,
    pub amps_min: f64,
    pub amps_max: f64,
    pub volts: f64,
    pub volts_min: f64,
    pub volts_max: f64,
    /// Highest current range a valid point in the block was read on (0 LOW, 1 MID, 2 HIGH), for the range strip.
    pub range: u8,
    /// Mean of v*i over the valid samples of the block, per raw sample.
    pub watts: f64,
    pub watts_min: f64,
    pub watts_max: f64,
    /// Points in the block that were gaps.
    pub gaps: u32,
    /// Points in the block (valid and gaps).
    pub n: u32,
    /// Valid points in the block: the weight of its means.
    pub ok: u32,
    /// Of the gaps, the points where only the current has no value. The voltage of the block holds them.
    pub v_only: u32,
    /// Points without a value by kind, short pauses that are no gap too. Never came:
    pub lost: u32,
    /// Lost and in the gap as well, what 32 bits do not hold: a hole of 3 h and longer.
    pub more: u64,
    /// Left out by the unit while it set the voltage.
    pub skipped: u32,
    /// The unit measured something else, or could not measure the current.
    pub unmeasured: u32,
    /// Sum over the slots of short pauses of what they count for charge and energy: amperes and watts.
    pub fill_a: f64,
    pub fill_w: f64,
    /// Why the block misses points: lost before not measured before skipped. Points that are no gap count too.
    pub cause: Option<Cause>,
}

impl Block {
    /// Slots the unit used for something else: time the block's means stand for. Not in mode Off.
    pub fn quiet(&self) -> u32 {
        self.n.saturating_sub(self.ok.saturating_add(self.gaps))
    }
}

/// Exact combination of blocks (or of raw points): sums of the raw samples, never a mean of means. A block with
/// `ok` valid samples adds `ok * mean`, so blocks of different size or with gaps weigh right.
#[derive(Clone, Copy, Debug, Default)]
pub struct Agg {
    pub ok: u64,
    pub gaps: u64,
    /// Slots without a value that are no gap: they count as time.
    pub quiet: u64,
    sa: Sum,
    sv: Sum,
    sp: Sum,
    fill_a: Sum,
    fill_w: Sum,
    pub amin: f64,
    pub amax: f64,
    pub vmin: f64,
    pub vmax: f64,
    pub pmin: f64,
    pub pmax: f64,
}

impl Agg {
    pub fn new() -> Self {
        Agg { amin: f64::MAX, amax: f64::MIN, vmin: f64::MAX, vmax: f64::MIN, pmin: f64::MAX, pmax: f64::MIN, ..Default::default() }
    }
    pub fn add_block(&mut self, b: &Block) {
        self.gaps += b.gaps as u64 + b.more;
        self.quiet += b.quiet() as u64;
        self.fill_a.add(b.fill_a);
        self.fill_w.add(b.fill_w);
        if b.ok == 0 {
            return;
        }
        let w = b.ok as f64;
        self.ok += b.ok as u64;
        self.sa.add(b.amps * w);
        self.sv.add(b.volts * w);
        self.sp.add(b.watts * w);
        self.amin = self.amin.min(b.amps_min);
        self.amax = self.amax.max(b.amps_max);
        self.vmin = self.vmin.min(b.volts_min);
        self.vmax = self.vmax.max(b.volts_max);
        self.pmin = self.pmin.min(b.watts_min);
        self.pmax = self.pmax.max(b.watts_max);
    }
    pub fn add_point(&mut self, p: &Point) {
        if p.skip {
            self.quiet += 1;
            self.fill_a.add(p.amps);
            self.fill_w.add(p.watts);
            return;
        }
        if !p.ok {
            self.gaps += 1;
            return;
        }
        let w = p.amps * p.volts;
        self.ok += 1;
        self.sa.add(p.amps);
        self.sv.add(p.volts);
        self.sp.add(w);
        self.amin = self.amin.min(p.amps);
        self.amax = self.amax.max(p.amps);
        self.vmin = self.vmin.min(p.volts);
        self.vmax = self.vmax.max(p.volts);
        self.pmin = self.pmin.min(w);
        self.pmax = self.pmax.max(w);
    }
    /// Mean current, volts, power over the valid samples; None when there are none.
    pub fn mean_amps(&self) -> Option<f64> {
        (self.ok > 0).then(|| self.sa.get() / self.ok as f64)
    }
    pub fn mean_volts(&self) -> Option<f64> {
        (self.ok > 0).then(|| self.sv.get() / self.ok as f64)
    }
    pub fn mean_watts(&self) -> Option<f64> {
        (self.ok > 0).then(|| self.sp.get() / self.ok as f64)
    }
    /// Seconds covered: the valid samples and the slots the unit used for something else.
    pub fn seconds(&self) -> f64 {
        (self.ok + self.quiet) as f64 / crate::SPS_CHANNEL as f64
    }
    /// Charge in coulombs and energy in joules: the valid samples, and the short pauses with the mean of their neighbours.
    pub fn coulombs(&self) -> f64 {
        (self.sa.get() + self.fill_a.get()) / crate::SPS_CHANNEL as f64
    }
    pub fn joules(&self) -> f64 {
        (self.sp.get() + self.fill_w.get()) / crate::SPS_CHANNEL as f64
    }
}

fn worse(a: Option<Cause>, b: Cause) -> Option<Cause> {
    let rank = |c: Cause| match c {
        Cause::Lost => 2,
        Cause::Unmeasured | Cause::Below => 1,
        Cause::Skipped => 0,
    };
    Some(a.filter(|a| rank(*a) >= rank(b)).unwrap_or(b))
}

pub struct Reducer {
    pub mode: AvgMode,
    pub factor: u32,
    acc: Acc,
    /// Time of the newest point.
    last: Option<u64>,
    /// Added to a point's time to place it on the blocks' grid: the offset of this reader's time from the plot's.
    pub shift: u64,
}

#[derive(Default)]
struct Acc {
    t0: u64,
    n: u32,
    ok: u32,
    gaps: u32,
    /// Lost samples no point stands for.
    holes: u64,
    v_only: u32,
    lost: u32,
    skipped: u32,
    unmeasured: u32,
    cause: Option<Cause>,
    svo: Sum,
    fill_a: Sum,
    fill_w: Sum,
    sa: Sum,
    sv: Sum,
    sp: Sum,
    pmin: f64,
    pmax: f64,
    amin: f64,
    amax: f64,
    vmin: f64,
    vmax: f64,
    range: u8,
    first: Option<Point>,
}

impl Acc {
    /// The count a point without a value goes into.
    fn of(&mut self, p: &Point) -> &mut u32 {
        match p.cause {
            _ if p.v_only => &mut self.unmeasured,
            Cause::Lost => &mut self.lost,
            Cause::Skipped => &mut self.skipped,
            Cause::Unmeasured | Cause::Below => &mut self.unmeasured,
        }
    }
}

impl Reducer {
    /// `rate`: output points per second, one of `crate::RATES`.
    pub fn new(rate: u32, mode: AvgMode) -> Self {
        let factor = (crate::SPS_CHANNEL / rate.max(1)).max(1);
        Reducer { mode, factor, acc: Acc::default(), last: None, shift: 0 }
    }

    /// Blocks lie on a fixed grid of the time: every reader of the same samples makes the same blocks, also after lost
    /// samples and pauses, so a peak of a rate is the same wherever it is looked at.
    pub fn push(&mut self, p: &Point, out: &mut Vec<Block>) {
        let f = self.factor as u64;
        let at = p.t + self.shift;
        if self.acc.n > 0 && at / f != (self.acc.t0 + self.shift) / f {
            out.push(self.finish());
        }
        let a = &mut self.acc;
        if a.n == 0 {
            *a = Acc { t0: p.t, pmin: f64::MAX, pmax: f64::MIN, amin: f64::MAX, amax: f64::MIN, vmin: f64::MAX, vmax: f64::MIN, ..Default::default() };
            a.first = Some(*p);
        }
        // The middle of a long hole comes without points (pair.rs), and so does the time before a frame without samples: lost too.
        if let Some(d) = self.last.replace(p.t).and_then(|l| p.t.checked_sub(l + 1)).filter(|d| *d > 0) {
            a.holes += d;
        }
        a.n += 1;
        if p.ok && a.first.is_some_and(|f| f.skip) {
            a.first = Some(*p);
        }
        if !p.ok && !p.v_only {
            a.cause = worse(a.cause, p.cause);
        }
        if !p.ok {
            *a.of(p) += 1;
        }
        if p.skip {
            a.fill_a.add(p.amps);
            a.fill_w.add(p.watts);
        } else if p.ok {
            a.ok += 1;
            let w = p.amps * p.volts;
            a.sa.add(p.amps);
            a.sv.add(p.volts);
            a.sp.add(w);
            a.pmin = a.pmin.min(w);
            a.pmax = a.pmax.max(w);
            a.amin = a.amin.min(p.amps);
            a.amax = a.amax.max(p.amps);
            a.vmin = a.vmin.min(p.volts);
            a.vmax = a.vmax.max(p.volts);
            a.range = a.range.max(p.range);
        } else {
            a.gaps += 1;
            if p.v_only {
                a.v_only += 1;
                a.range = a.range.max(p.range);
                a.svo.add(p.volts);
                a.vmin = a.vmin.min(p.volts);
                a.vmax = a.vmax.max(p.volts);
            }
        }
        // The block's last sample: no wait for the next point.
        if a.n >= self.factor || (f > 1 && at % f == f - 1) {
            out.push(self.finish());
        }
    }

    /// The end of the data: the last block, however short. Without it its samples are in no block.
    pub fn flush(&mut self, out: &mut Vec<Block>) {
        if self.acc.n > 0 {
            out.push(self.finish());
        }
    }

    fn finish(&mut self) -> Block {
        let a = std::mem::take(&mut self.acc);
        let mut b = Block { t: a.t0, gaps: a.gaps, n: a.n, ok: a.ok, v_only: a.v_only, lost: a.lost, skipped: a.skipped, unmeasured: a.unmeasured, cause: a.cause, range: a.range, fill_a: a.fill_a.get(), fill_w: a.fill_w.get(), ..Default::default() };
        match self.mode {
            AvgMode::Off => {
                let f = a.first.unwrap_or(Point { t: a.t0, amps: 0.0, volts: 0.0, range: 0, ok: false, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
                (b.fill_a, b.fill_w) = if f.skip { (f.amps, f.watts) } else { (0.0, 0.0) };
                let f = if f.skip { Point { amps: 0.0, ..f } } else { f };
                b.amps = f.amps;
                b.volts = f.volts;
                b.amps_min = f.amps;
                b.amps_max = f.amps;
                b.volts_min = f.volts;
                b.volts_max = f.volts;
                b.watts = f.amps * f.volts;
                b.watts_min = b.watts;
                b.watts_max = b.watts;
                b.ok = f.ok as u32;
                b.gaps = (!f.ok && !f.skip) as u32;
                b.v_only = f.v_only as u32;
                let mut one = Acc::default();
                if !f.ok {
                    *one.of(&f) = 1;
                }
                (b.lost, b.skipped, b.unmeasured) = (one.lost, one.skipped, one.unmeasured);
                b.cause = (!f.ok && !f.v_only).then_some(f.cause);
                b.range = f.range;
            }
            AvgMode::Mean | AvgMode::MinMax if a.ok > 0 => {
                b.amps = a.sa.get() / a.ok as f64;
                b.volts = a.sv.get() / a.ok as f64;
                b.watts = a.sp.get() / a.ok as f64;
                b.watts_min = a.pmin;
                b.watts_max = a.pmax;
                b.amps_min = a.amin;
                b.amps_max = a.amax;
                b.volts_min = a.vmin;
                b.volts_max = a.vmax;
            }
            _ if a.v_only > 0 => {
                b.volts = a.svo.get() / a.v_only as f64;
                b.volts_min = a.vmin;
                b.volts_max = a.vmax;
            }
            _ => {}
        }
        let h = a.holes.min((u32::MAX - b.lost.max(b.gaps)) as u64);
        b.lost += h as u32;
        b.gaps += h as u32;
        b.more = a.holes - h;
        b
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn pt(t: u64, a: f64, ok: bool) -> Point {
        Point { t, amps: a, volts: 1.0, range: 0, ok, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 }
    }

    #[test]
    fn a_short_time_without_points_is_lost_too() {
        // Samples lost before a frame without samples (pair.rs): the time goes on, no points come.
        for (gap, mode) in [(1u64, AvgMode::Mean), (1302, AvgMode::Mean), (1302, AvgMode::Off), (50_000, AvgMode::MinMax)] {
            let (mut r, mut out) = (Reducer::new(if mode == AvgMode::Off { 400_000 } else { 10_000 }, mode), Vec::new());
            for t in (0..100).chain(100 + gap..200 + gap) {
                r.push(&pt(t, 1.0, true), &mut out);
            }
            r.flush(&mut out);
            assert_eq!(out.iter().map(|b| u64::from(b.lost)).sum::<u64>(), gap, "{gap} {mode:?}");
        }
    }

    /// A night without the unit.
    #[test]
    fn a_hole_of_ten_hours_has_all_its_samples() {
        let (mut r, mut out, gap) = (Reducer::new(1000, AvgMode::Mean), Vec::new(), 36_000 * 400_000u64);
        for t in (0..800).chain(800 + gap..1600 + gap) {
            r.push(&pt(t, 1.0, true), &mut out);
        }
        r.flush(&mut out);
        assert_eq!(out.iter().map(|b| u64::from(b.lost) + b.more).sum::<u64>(), gap);
        let mut all = Agg::new();
        out.iter().for_each(|b| all.add_block(b));
        assert_eq!((all.gaps, all.ok, all.quiet), (gap, 1600, 0));
    }

    #[test]
    fn voltage_goes_on_while_the_current_has_no_value() {
        let mut out = Vec::new();
        let mut r = Reducer::new(100_000, AvgMode::Mean);
        for t in 0..8 {
            let mut q = pt(t, 5.0, false);
            q.volts = t as f64;
            q.v_only = true;
            r.push(&q, &mut out);
        }
        let b = out[1];
        assert_eq!((b.volts, b.volts_min, b.volts_max), (5.5, 4.0, 7.0));
        assert_eq!((b.ok, b.gaps, b.v_only, b.amps, b.watts), (0, 4, 4, 0.0, 0.0));
    }

    #[test]
    fn mean_and_minmax_and_gaps() {
        let mut r = Reducer::new(100_000, AvgMode::MinMax); // factor 4
        let mut out = Vec::new();
        for (t, a) in [1.0, 3.0, 2.0, 10.0].iter().enumerate() {
            r.push(&pt(t as u64, *a, true), &mut out);
        }
        for t in 4..8 {
            r.push(&pt(t, 1.0, t != 5), &mut out);
        }
        assert_eq!(out.len(), 2);
        assert_eq!(out[0].amps, 4.0);
        assert_eq!((out[0].amps_min, out[0].amps_max), (1.0, 10.0));
        assert_eq!(out[1].gaps, 1);
        let mut r = Reducer::new(200_000, AvgMode::MinMax); // factor 2
        let mut q = Point { t: 0, amps: 1.0, volts: 1.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 };
        r.push(&q, &mut out);
        q.range = 2;
        r.push(&q, &mut out);
        assert_eq!(out[2].range, 2);
    }

    /// Synthetic record where v and i are correlated, blocks are unequal (gaps), so mean(v)*mean(i) and the mean
    /// of the row means both differ from the true mean of v*i.
    fn record() -> Vec<Point> {
        (0..40u64)
            .map(|t| {
                let x = t as f64;
                let ok = !(t == 5 || t == 6 || t == 7 || (20..23).contains(&t)); // blocks of 4: 1, 1(+), 2 gaps...
                Point { t, amps: 0.001 * (1.0 + (x * 0.7).sin() * 0.9) + x * 1e-4, volts: 3.0 + (x * 0.7).sin() * 1.5 + x * 0.01, range: 0, ok, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 }
            })
            .collect()
    }

    fn true_means(pts: &[Point]) -> (f64, f64, f64, usize) {
        let ok: Vec<&Point> = pts.iter().filter(|p| p.ok).collect();
        let n = ok.len() as f64;
        (ok.iter().map(|p| p.amps).sum::<f64>() / n, ok.iter().map(|p| p.volts).sum::<f64>() / n, ok.iter().map(|p| p.amps * p.volts).sum::<f64>() / n, ok.len())
    }

    #[test]
    fn power_is_mean_of_v_times_i_not_product_or_row_means() {
        let pts = record();
        let (ma, mv, mp, nok) = true_means(&pts);
        let mut r = Reducer::new(100_000, AvgMode::Mean); // blocks of 4
        let mut rows = Vec::new();
        for p in &pts {
            r.push(p, &mut rows);
        }
        assert_eq!(rows.len(), 10);
        // The wrong ways differ from the truth by far more than rounding.
        let prod = ma * mv;
        let mean_of_rows = rows.iter().filter(|b| b.ok > 0).map(|b| b.amps * b.volts).sum::<f64>() / rows.iter().filter(|b| b.ok > 0).count() as f64;
        let rows_mean_p = rows.iter().filter(|b| b.ok > 0).map(|b| b.watts).sum::<f64>() / rows.iter().filter(|b| b.ok > 0).count() as f64;
        eprintln!("true {mp:.15e} V*I {prod:.15e} rows(a*v) {mean_of_rows:.15e} rows(p) {rows_mean_p:.15e}");
        assert!(((prod - mp) / mp).abs() > 1e-3);
        assert!(((mean_of_rows - mp) / mp).abs() > 1e-3);
        assert!(((rows_mean_p - mp) / mp).abs() > 1e-4); // unweighted mean of row means is wrong with unequal blocks
        // Exact: blocks weighted by their valid count give the raw figure.
        let mut g = Agg::new();
        for b in &rows {
            g.add_block(b);
        }
        assert_eq!(g.ok as usize, nok);
        assert_eq!(g.gaps, 6);
        assert!(((g.mean_watts().unwrap() - mp) / mp).abs() < 1e-12);
        assert!(((g.mean_amps().unwrap() - ma) / ma).abs() < 1e-12);
        assert!(((g.mean_volts().unwrap() - mv) / mv).abs() < 1e-12);
        // Same from raw points.
        let mut h = Agg::new();
        for p in &pts {
            h.add_point(p);
        }
        assert!(((h.mean_watts().unwrap() - mp) / mp).abs() < 1e-14);
        assert_eq!((h.pmin, h.pmax), (g.pmin, g.pmax));
        // Power min/max are of the products, not of min V times min I.
        let pm = pts.iter().filter(|p| p.ok).map(|p| p.amps * p.volts).fold(f64::MAX, f64::min);
        assert_eq!(h.pmin, pm);
    }

    #[test]
    fn the_last_short_block_is_given_once() {
        let pts = record();
        for (rate, n) in [(400_000, 40), (100_000, 10), (57_142, 6), (10, 1)] {
            let mut r = Reducer::new(rate, AvgMode::Mean);
            let mut rows = Vec::new();
            pts.iter().for_each(|p| r.push(p, &mut rows));
            r.flush(&mut rows);
            r.flush(&mut rows);
            assert_eq!(rows.len(), n);
            let mut g = Agg::new();
            rows.iter().for_each(|b| g.add_block(b));
            assert_eq!((g.ok, g.gaps, rows.iter().map(|b| b.n).sum::<u32>()), (34, 6, 40));
        }
    }

    #[test]
    fn one_sample_empty_and_all_gaps() {
        let mut g = Agg::new();
        assert!(g.mean_watts().is_none());
        g.add_point(&Point { t: 0, amps: 0.5, volts: 4.0, range: 1, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        assert_eq!(g.mean_watts(), Some(2.0));
        assert_eq!((g.pmin, g.pmax), (2.0, 2.0));
        let mut g = Agg::new();
        g.add_point(&Point { t: 0, amps: 9.0, volts: 9.0, range: 0, ok: false, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        assert!(g.mean_watts().is_none());
        assert_eq!(g.gaps, 1);
        // A block with only gaps adds nothing and is counted.
        let mut r = Reducer::new(200_000, AvgMode::Mean);
        let mut out = Vec::new();
        r.push(&pt(0, 1.0, false), &mut out);
        r.push(&pt(1, 1.0, false), &mut out);
        assert_eq!((out[0].ok, out[0].gaps, out[0].watts), (0, 2, 0.0));
        let mut g = Agg::new();
        g.add_block(&out[0]);
        assert!(g.mean_watts().is_none());
        assert_eq!(g.gaps, 2);
    }

    #[test]
    fn blocks_stay_on_the_grid_after_a_pause() {
        let mut r = Reducer::new(100_000, AvgMode::Mean); // factor 4
        let mut out = Vec::new();
        for t in [0, 1, 6, 7, 8, 9, 10, 11] {
            r.push(&pt(t, t as f64, true), &mut out);
        }
        assert_eq!(out.iter().map(|b| (b.t, b.n)).collect::<Vec<_>>(), [(0, 2), (6, 2), (8, 4)]);
    }

    #[test]
    fn a_block_says_why_points_are_missing() {
        let of = |cs: &[(Cause, bool, bool)]| {
            let mut r = Reducer::new(100_000, AvgMode::Mean); // factor 4
            let mut out = Vec::new();
            for (t, &(cause, ok, skip)) in cs.iter().enumerate() {
                r.push(&Point { cause, skip, ..pt(t as u64, 1.0, ok) }, &mut out);
            }
            let b = out[0];
            assert_eq!(b.lost + b.skipped + b.unmeasured, b.gaps + b.quiet());
            (b.gaps, b.lost, b.cause)
        };
        let (l, s, u) = (Cause::Lost, Cause::Skipped, Cause::Unmeasured);
        let good = (l, true, false);
        assert_eq!(of(&[good; 4]), (0, 0, None));
        assert_eq!(of(&[good, (s, false, false), (u, false, false), (l, false, false)]), (3, 1, Some(l)));
        assert_eq!(of(&[good, (s, false, false), (u, false, false), good]), (2, 0, Some(u)));
        assert_eq!(of(&[(s, false, true); 4]), (0, 0, Some(s))); // a pause: no gap count, still named
    }
}
