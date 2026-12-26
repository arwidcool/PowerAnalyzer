//! Per-pixel min/max envelope for the plot: any number of points to `cols` columns, so 400 kSPS draws smooth
//! and no spike disappears between pixels. A column with any gap is flagged for the plot to mark.

use crate::pair::Point;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Envelope {
    pub amin: Vec<f32>,
    pub amax: Vec<f32>,
    pub vmin: Vec<f32>,
    pub vmax: Vec<f32>,
    /// 1 where the column holds a gap, 2 where it holds nothing.
    pub mark: Vec<u8>,
}

impl Envelope {
    /// Build `cols` columns from the points with t in [t0, t1).
    pub fn build(points: &[Point], t0: u64, t1: u64, cols: usize) -> Envelope {
        let cols = cols.max(1);
        let mut e = Envelope {
            amin: vec![f32::MAX; cols],
            amax: vec![f32::MIN; cols],
            vmin: vec![f32::MAX; cols],
            vmax: vec![f32::MIN; cols],
            mark: vec![2; cols],
        };
        let span = (t1.saturating_sub(t0)).max(1) as f64;
        for p in points {
            if p.t < t0 || p.t >= t1 {
                continue;
            }
            let c = (((p.t - t0) as f64 / span) * cols as f64) as usize;
            let c = c.min(cols - 1);
            if p.skip {
                continue;
            }
            if !p.ok {
                e.mark[c] = 1;
                continue;
            }
            if e.mark[c] == 2 {
                e.mark[c] = 0;
            }
            let (a, v) = (p.amps as f32, p.volts as f32);
            e.amin[c] = e.amin[c].min(a);
            e.amax[c] = e.amax[c].max(a);
            e.vmin[c] = e.vmin[c].min(v);
            e.vmax[c] = e.vmax[c].max(v);
        }
        e
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn spike_survives() {
        let mut pts: Vec<Point> = (0..1000).map(|t| Point { t, amps: 0.001, volts: 3.3, range: 1, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 }).collect();
        pts[537].amps = 0.5;
        pts[10].ok = false;
        let e = Envelope::build(&pts, 0, 1000, 10);
        assert_eq!(e.amax[5], 0.5);
        assert_eq!(e.mark[0], 1);
        assert_eq!(e.mark[9], 0);
    }
}
