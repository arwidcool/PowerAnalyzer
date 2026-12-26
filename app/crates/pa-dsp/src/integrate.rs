//! Charge (coulombs) and energy (joules) from the raw points: each stands for its slot. The current went on while the
//! unit measured something else for a slot: those count with the mean of the points beside them (pair.rs). Gap points add nothing and are
//! counted, so a total with gaps is shown as incomplete, never as a full figure.

use crate::pair::Point;
use crate::stats::Sum;

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Integrator {
    qs: Sum,
    js: Sum,
    pub points: u64,
    pub gaps: u64,
    /// Slots the unit used for something else (`Point::skip`), in the sums with the mean of their neighbours.
    pub quiet: u64,
}

impl Integrator {
    pub fn push(&mut self, p: &Point) {
        if p.skip {
            self.quiet += 1;
            self.qs.add(p.amps);
            self.js.add(p.watts);
            return;
        }
        if !p.ok {
            self.gaps += 1;
            return;
        }
        self.points += 1;
        self.qs.add(p.amps);
        self.js.add(p.amps * p.volts);
    }
    /// Charge in coulombs.
    pub fn coulombs(&self) -> f64 {
        self.qs.get() / crate::SPS_CHANNEL as f64
    }
    /// Energy in joules: the sum of v*i per raw sample.
    pub fn joules(&self) -> f64 {
        self.js.get() / crate::SPS_CHANNEL as f64
    }
    pub fn mah(&self) -> f64 {
        self.coulombs() / 3.6
    }
    pub fn wh(&self) -> f64 {
        self.joules() / 3600.0
    }
    pub fn complete(&self) -> bool {
        self.gaps == 0
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn one_second_at_one_amp() {
        let mut i = Integrator::default();
        for t in 0..400_000u64 {
            i.push(&Point { t, amps: 1.0, volts: 5.0, range: 2, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
        }
        assert!((i.coulombs() - 1.0).abs() < 1e-9);
        assert!((i.joules() - 5.0).abs() < 1e-9);
        assert!(i.complete());
    }

    /// 10 mA for 10 s, 1 slot in 4,000 not measured, then 100 samples lost.
    #[test]
    fn slots_not_measured_count_as_time_lost_ones_do_not() {
        let mut i = Integrator::default();
        for t in 0..4_000_000u64 {
            let skip = t % 4000 == 2015;
            i.push(&Point { t, amps: 0.01, volts: 5.0, range: 1, ok: !skip, skip, v_only: false, cause: crate::pair::Cause::Unmeasured, own: false, watts: 0.05 });
        }
        assert_eq!((i.points, i.quiet, i.gaps), (3_999_000, 1000, 0));
        assert!((i.coulombs() / 0.1 - 1.0).abs() < 1e-12 && (i.joules() / 0.5 - 1.0).abs() < 1e-12);
        for t in 0..100 {
            i.push(&Point { t, amps: 0.0, volts: 0.0, range: 0, ok: false, skip: false, v_only: false, cause: crate::pair::Cause::Lost, own: false, watts: 0.0 });
        }
        assert!((i.coulombs() / 0.1 - 1.0).abs() < 1e-12 && i.gaps == 100 && !i.complete());
        let mut e = Integrator::default();
        e.push(&Point { t: 0, amps: 0.0, volts: 0.0, range: 0, ok: false, skip: true, v_only: false, cause: crate::pair::Cause::Unmeasured, own: false, watts: 0.0 });
        assert_eq!((e.coulombs(), e.joules()), (0.0, 0.0));
    }

    #[test]
    fn energy_is_sum_of_v_times_i_with_gaps_counted() {
        let mut i = Integrator::default();
        let mut want = 0.0;
        for t in 0..1000u64 {
            let (a, v) = (0.5 + (t as f64 * 0.3).sin() * 0.4, 5.0 + (t as f64 * 0.3).sin() * 2.0);
            let ok = t % 10 != 3;
            i.push(&Point { t, amps: a, volts: v, range: 0, ok, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 });
            if ok {
                want += a * v / 400_000.0;
            }
        }
        assert_eq!((i.points, i.gaps), (900, 100));
        assert!(!i.complete());
        assert!(((i.joules() - want) / want).abs() < 1e-12);
        let e = Integrator::default();
        assert_eq!((e.joules(), e.coulombs()), (0.0, 0.0));
    }
}
