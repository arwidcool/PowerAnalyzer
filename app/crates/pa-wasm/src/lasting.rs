//! Trigger on time: a level held too long, a pulse too short, or a pulse that did not come. Every raw sample is looked
//! at. A time is only judged when it is known: lost samples start it over, and a pulse whose start was not seen is never
//! called too short.

use pa_dsp::pair::logic_points;
use pa_dsp::Point;

/// What the watch waits for.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Kind {
    /// Held this long: at the sample that makes it so, once for each pulse.
    Longer,
    /// Over before this time: at its end.
    Shorter,
    /// No start of a pulse within this time of the one before: once, until a pulse comes.
    Missing,
}

/// What is watched.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Source {
    Amps,
    Volts,
    Watts,
    /// A logic line.
    Line(u8),
}

pub struct Lasting {
    src: Source,
    kind: Kind,
    /// The pulse is over the level, else under it.
    high: bool,
    level: f64,
    /// How far back past the level ends a pulse.
    hyst: f64,
    /// Samples.
    time: f64,
    on: Option<bool>,
    /// First sample of the pulse, and whether its start was seen.
    since: u64,
    known: bool,
    /// Start of the last pulse, or the first sample looked at.
    mark: u64,
    done: bool,
    last: u64,
    seq: Option<u32>,
    hole: bool,
    hole_at: Option<u64>,
    pub out: Vec<f64>,
}

const KEEP: usize = 4096;

impl Lasting {
    pub fn new(src: Source, kind: Kind, high: bool, level: f64, hyst: f64, time: f64) -> Lasting {
        Lasting { src, kind, high, level, hyst, time, on: None, since: 0, known: false, mark: 0, done: false, last: 0, seq: None, hole: false, hole_at: None, out: Vec::new() }
    }

    fn fire(&mut self, t: u64) {
        if self.out.len() < KEEP {
            self.out.push(t as f64);
        }
    }

    /// The next frame, its first point at `t`. One missing before it: the time starts over there. Its points can come later.
    pub fn missing(&mut self, seq: u32, t: u64) {
        self.hole = self.seq.replace(seq).is_some_and(|s| seq != s.wrapping_add(1));
        if self.hole {
            self.hole_at = Some(t);
        }
    }

    /// The level at sample t.
    fn step(&mut self, t: u64, on: bool) {
        if t < self.last {
            self.on = None; // a new run of the unit counts from zero
        }
        self.last = t;
        match self.on {
            None => {
                (self.since, self.mark, self.known, self.done) = (t, t, false, false);
            }
            Some(false) if on => {
                (self.since, self.mark, self.known, self.done) = (t, t, true, false);
            }
            Some(true) if !on && self.kind == Kind::Shorter && self.known && ((t - self.since) as f64) < self.time => self.fire(t),
            _ => {}
        }
        self.on = Some(on);
        let due = match self.kind {
            Kind::Longer => on && (t - self.since) as f64 >= self.time,
            Kind::Missing => (t - self.mark) as f64 > self.time,
            Kind::Shorter => false,
        };
        if due && !self.done {
            self.done = true;
            self.fire(t);
        }
    }

    pub fn point(&mut self, p: &Point) {
        if matches!(self.src, Source::Line(_)) {
            return;
        }
        if self.hole_at.is_some_and(|t| p.t >= t) {
            (self.on, self.hole_at) = (None, None);
        }
        if !(p.ok || (p.v_only && self.src == Source::Volts)) {
            // A planned pause of the ADC hides nothing long; lost samples do.
            if !p.skip {
                self.on = None;
            }
            return;
        }
        let x = match self.src {
            Source::Amps => p.amps,
            Source::Volts => p.volts,
            _ => p.amps * p.volts,
        };
        let was = self.on == Some(true);
        let on = if self.high { x >= if was { self.level - self.hyst } else { self.level } } else { x <= if was { self.level + self.hyst } else { self.level } };
        self.step(p.t, on);
    }

    /// The logic samples of a frame that starts at time `at`, in 0.25 us.
    pub fn frame(&mut self, f: &pa_proto::Frame<'_>, at: u64) {
        let Source::Line(l) = self.src else { return };
        if self.hole || f.hdr.lost_gap > 0 {
            self.on = None;
        }
        if f.hdr.count == 0 {
            return;
        }
        if f.logic.is_empty() || f.hdr.logic_mask() >> l & 1 == 0 {
            self.on = None;
            return;
        }
        for (t, b) in logic_points(f, at) {
            self.step(t, (b >> l & 1 != 0) == self.high);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn pt(t: u64, amps: f64) -> Point {
        Point { t, amps, volts: 3.0, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 }
    }
    fn lost(t: u64) -> Point {
        Point { ok: false, ..pt(t, 0.0) }
    }
    /// Samples 1 where a pulse is, from its start and length.
    fn run(w: &mut Lasting, n: u64, pulses: &[(u64, u64)], holes: &[(u64, u64)]) -> Vec<f64> {
        for t in 0..n {
            let in_any = |s: &[(u64, u64)]| s.iter().any(|&(a, len)| t >= a && t < a + len);
            w.point(&if in_any(holes) { lost(t) } else { pt(t, if in_any(pulses) { 1.0 } else { 0.0 }) });
        }
        std::mem::take(&mut w.out)
    }
    fn amps(kind: Kind, time: f64) -> Lasting {
        Lasting::new(Source::Amps, kind, true, 0.5, 0.05, time)
    }

    #[test]
    fn longer_fires_once_at_the_sample() {
        assert_eq!(run(&mut amps(Kind::Longer, 100.0), 1000, &[(50, 99), (200, 100), (400, 300)], &[]), vec![500.0]);
        // A pulse of exactly 101 samples is 100 sample times from its first to its last.
        assert_eq!(run(&mut amps(Kind::Longer, 100.0), 1000, &[(200, 101)], &[]), vec![300.0]);
    }

    #[test]
    fn shorter_fires_at_the_end() {
        assert_eq!(run(&mut amps(Kind::Shorter, 100.0), 1000, &[(50, 99), (200, 100), (400, 1), (999, 1)], &[]), vec![149.0, 401.0]);
    }

    #[test]
    fn missing_counts_from_start_to_start_and_says_it_once() {
        // Every 100, the one at 300 is not there.
        assert_eq!(run(&mut amps(Kind::Missing, 110.0), 700, &[(100, 10), (200, 10), (400, 10), (500, 10)], &[]), vec![311.0, 611.0]);
        // Dead from the start.
        assert_eq!(run(&mut amps(Kind::Missing, 110.0), 700, &[], &[]), vec![111.0]);
    }

    #[test]
    fn a_level_held_from_before_is_too_long_but_never_too_short() {
        assert_eq!(run(&mut amps(Kind::Longer, 100.0), 300, &[(0, 300)], &[]), vec![100.0]);
        assert_eq!(run(&mut amps(Kind::Shorter, 100.0), 300, &[(0, 20)], &[]), Vec::<f64>::new());
    }

    #[test]
    fn lost_samples_start_the_time_over() {
        // 400 long, lost in the middle: 200 before, 150 after.
        assert_eq!(run(&mut amps(Kind::Longer, 250.0), 1000, &[(100, 400)], &[(300, 50)]), Vec::<f64>::new());
        assert_eq!(run(&mut amps(Kind::Longer, 120.0), 1000, &[(100, 400)], &[(300, 50)]), vec![220.0, 470.0]);
        assert_eq!(run(&mut amps(Kind::Shorter, 100.0), 1000, &[(100, 90)], &[(150, 10)]), Vec::<f64>::new());
        // The pulse could be in the hole.
        assert_eq!(run(&mut amps(Kind::Missing, 100.0), 260, &[(10, 5)], &[(80, 90)]), Vec::<f64>::new());
    }

    #[test]
    fn a_pause_of_the_adc_changes_nothing() {
        let mut w = amps(Kind::Longer, 100.0);
        for t in 0..300u64 {
            w.point(&if t % 40 < 3 { Point { skip: true, ..lost(t) } } else { pt(t, if t >= 50 { 1.0 } else { 0.0 }) });
        }
        assert_eq!(w.out, vec![150.0]);
    }

    #[test]
    fn noise_at_the_level_is_one_pulse() {
        let mut w = Lasting::new(Source::Amps, Kind::Shorter, true, 0.5, 0.05, 100.0);
        for t in 0..1000u64 {
            let base = if (100..500).contains(&t) { 0.5 } else { 0.0 };
            w.point(&pt(t, base + if t % 2 == 0 { 0.02 } else { -0.02 }));
        }
        assert!(w.out.is_empty());
        let mut raw = Lasting::new(Source::Amps, Kind::Shorter, true, 0.5, 0.0, 100.0);
        for t in 0..1000u64 {
            let base = if (100..500).contains(&t) { 0.5 } else { 0.0 };
            raw.point(&pt(t, base + if t % 2 == 0 { 0.02 } else { -0.02 }));
        }
        assert!(raw.out.len() > 100, "without the distance back every crossing is a pulse");
    }

    #[test]
    fn under_the_level_and_voltage_without_current() {
        let mut w = Lasting::new(Source::Volts, Kind::Longer, false, 2.0, 0.1, 50.0);
        for t in 0..400u64 {
            w.point(&Point { volts: if (100..200).contains(&t) { 1.5 } else { 3.0 }, ok: false, v_only: true, ..pt(t, 0.0) });
        }
        assert_eq!(w.out, vec![150.0]);
    }

    #[test]
    fn a_missing_frame_starts_the_time_over() {
        use pa_proto::Header;
        let go = |skip: Option<u32>| {
            let mut p = crate::Processor::new(400_000, 0, 400_000, 0);
            p.watch_time(0, 0, true, -1.0, 0.0, 0.01); // every sample is over -1 A
            for q in (0..8u32).filter(|q| Some(*q) != skip) {
                let codes = [30_000u16; 2048];
                let flags: Vec<u8> = (0..2048).map(|k| if k % 2 == 1 { 3 } else { 0 }).collect();
                p.feed(&pa_proto::encode_frame(&Header { seq: q, run: 1, first: q * 2048, count: 2048, ..Default::default() }, &codes, &flags));
            }
            p.finish();
            p.take_timed()
        };
        assert_eq!(go(None), vec![4001.0]);
        // 3 frames before the hole, 7.68 ms, and 4 after it, 10.24 ms. The hole keeps its own 2.56 ms.
        assert_eq!(go(Some(3)), vec![4.0 * 1024.0 + 4000.0]);
    }

    #[test]
    fn logic_line() {
        use pa_proto::{Decoder, Header};
        let mut d = Decoder::new();
        let mut w = Lasting::new(Source::Line(2), Kind::Shorter, false, 0.0, 0.0, 30.0);
        for q in 0..4u32 {
            // Low for 20 samples across the end of frame 1, low for 60 in frame 3.
            let logic: Vec<u8> = (0..100u32).map(|k| { let t = q * 100 + k; if (190..210).contains(&t) || (310..370).contains(&t) { 0 } else { 4 } }).collect();
            d.feed(&pa_proto::encode_frame_logic(&Header { seq: q, first: q * 200, ..Default::default() }, &[30_000u16; 200], &[0u8; 200], 4, &logic));
        }
        let mut t = 0;
        while let Some(f) = d.next_frame() {
            w.missing(f.hdr.seq, t);
            w.frame(&f, t * 10);
            t += 100;
        }
        assert_eq!(w.out, vec![210.0]);
    }
}
