//! pa-wasm: the pa-dsp engine for JavaScript. Same pattern as BetterSPICE's bs-wasm: a stateful class kept in
//! wasm memory, input as byte or number slices, bulk output into caller-owned typed arrays (no allocation per call).
//!
//! Used by the web app served from the unit's SD card (raw PAS1 bytes arrive from the unit, all processing here)
//! and by the desktop UI when it reads a capture file.

#![forbid(unsafe_code)]

use pa_dsp::reduce::Block;
use pa_dsp::pair::Cause;
use pa_dsp::start::Starts;
use pa_dsp::{AvgMode, Integrator, Pairer, Point, Reducer, Stats};
use pa_proto::Decoder;
use wasm_bindgen::prelude::*;

mod lab;
pub use lab::Lab;
mod logic;
pub use logic::LogicLab;
mod lasting;
use lasting::{Kind, Lasting, Source};

#[wasm_bindgen(start)]
pub fn start() {
    console_error_panic_hook::set_once();
}

/// Engine version, for the app's version check against the unit.
#[wasm_bindgen]
pub fn version() -> String {
    env!("CARGO_PKG_VERSION").to_string()
}

fn mode(m: u32) -> AvgMode {
    match m {
        1 => AvgMode::Mean,
        2 => AvgMode::MinMax,
        _ => AvgMode::Off,
    }
}

/// Stride of one reduced row in `takeLive`/`takeRecord`: t, amps, amps_min, amps_max, volts, volts_min, volts_max, gaps
/// (negative: only the current has no value, the voltage is good. A part after the point: none of them lost, NOT_MEASURED
/// or SKIPPED), range (a row without a value and without a gap: -1 not measured, -2 skipped), then watts (exact mean of v*i per raw sample), watts_min, watts_max, ok (valid samples behind the row: the
/// weight of its means; a window mean is sum(mean*ok)/sum(ok), never a plain mean of rows), then the points without a
/// value by kind: lost, skipped, not measured. Those that are more than the gap count are short pauses.
/// Then what those count for charge and energy, the sum of amperes and of watts over them: the charge of a row is
/// (amps * ok + that) / 400000.
pub const ROW: usize = 18;
/// Added to the gap count of a row that lost nothing. Sums of the count stay right to one point in 2000 rows.
const NOT_MEASURED: f64 = 1.0 / 4096.0;
const SKIPPED: f64 = 2.0 / 4096.0;

/// Live processor: feed raw stream bytes, take reduced rows for the plot and the recording.
#[wasm_bindgen]
pub struct Processor {
    dec: Decoder,
    pair: Pairer,
    /// The charge of the unit's own capacitor, to the sample.
    starts: Starts,
    live: Reducer,
    rec: Reducer,
    pts: Vec<Point>,
    live_out: Vec<Block>,
    rec_out: Vec<Block>,
    /// The rows of one call as numbers.
    rows: Vec<f64>,
    stats_a: Stats,
    stats_v: Stats,
    stats_p: Stats,
    integ: Integrator,
    /// Frame sequence number and time of its first point, newest last (at most SEQ_KEEP), to line up a capture cut
    /// from the same bytes with this stream's time.
    seqs: std::collections::VecDeque<(u32, u64)>,
    /// Run, number, count, time of the first sample and points a sample of each of the newest frames: a pulse on the trigger port comes as a sample
    /// number of the unit.
    places: std::collections::VecDeque<(u32, u32, u32, u64, f64)>,
    first: Option<(u32, u64)>,
    /// Recording rows are made only while this is on, so nothing piles up when no one takes them.
    rec_on: bool,
    /// Samples add to the totals. Off while a fault is live.
    counting: bool,
    watch: Edges,
    timed: Option<Lasting>,
}

/// Edges of one logic line, for the trigger.
#[derive(Default)]
struct Edges {
    line: Option<u8>,
    /// The level before, and the sample after it.
    was: Option<(bool, u64)>,
    seq: Option<u32>,
    out: Vec<f64>,
}

impl Edges {
    /// `at`: time of the first sample, in 0.25 us.
    fn frame(&mut self, f: &pa_proto::Frame<'_>, at: u64) {
        let Some(l) = self.line else { return };
        let hole = self.seq.replace(f.hdr.seq).is_some_and(|s| f.hdr.seq != s.wrapping_add(1));
        if f.hdr.count == 0 {
            return;
        }
        if f.logic.is_empty() || f.hdr.logic_mask() >> l & 1 == 0 {
            self.was = None;
            return;
        }
        // A change across lost samples or a pause has no known time.
        let mut was = self.was.filter(|_| !hole);
        for (t, b) in pa_dsp::pair::logic_points(f, at) {
            let v = b >> l & 1 != 0;
            if was.is_some_and(|w| w.1 == t && w.0 != v) && self.out.len() < EDGES_KEEP {
                self.out.push(if v { t as f64 } else { -(t as f64) });
            }
            was = Some((v, t + 1));
        }
        self.was = was;
    }
}

const EDGES_KEEP: usize = 4096;

const SEQ_KEEP: usize = 1 << 22;
/// 16 s of frames.
const PLACE_KEEP: usize = 1 << 13;

impl Processor {
    fn take_points(&mut self) {
        for p in &self.pts {
            self.starts.push(p);
            if self.counting {
                // Before the relay has contact nothing reaches the device: 0 for the totals, the plot shows what is measured.
                let c = if p.own { Point { amps: 0.0, volts: 0.0, watts: 0.0, ..*p } } else { *p };
                self.integ.push(&c);
                if !c.skip {
                    self.stats_a.push(c.amps, c.ok);
                    self.stats_v.push(c.volts, c.ok);
                    self.stats_p.push(c.amps * c.volts, c.ok);
                }
            }
            if let Some(w) = &mut self.timed {
                w.point(p);
            }
            self.live.push(p, &mut self.live_out);
            if self.rec_on {
                self.rec.push(p, &mut self.rec_out);
            }
        }
    }
}

#[wasm_bindgen]
impl Processor {
    /// Rates in samples per second (400000 to 10), averaging 0 off, 1 mean, 2 min/max.
    #[wasm_bindgen(constructor)]
    pub fn new(live_rate: u32, live_avg: u32, rec_rate: u32, rec_avg: u32) -> Processor {
        Processor {
            dec: Decoder::new(),
            pair: Pairer::default(),
            starts: Starts::default(),
            live: Reducer::new(live_rate, mode(live_avg)),
            rec: Reducer::new(rec_rate, mode(rec_avg)),
            pts: Vec::new(),
            live_out: Vec::new(),
            rec_out: Vec::new(),
            rows: Vec::new(),
            stats_a: Stats::default(),
            stats_v: Stats::default(),
            stats_p: Stats::default(),
            integ: Integrator::default(),
            seqs: std::collections::VecDeque::new(),
            places: std::collections::VecDeque::new(),
            first: None,
            rec_on: false,
            counting: true,
            watch: Edges::default(),
            timed: None,
        }
    }

    /// This reader's time 0 is sample `offset` of the plot: the live blocks then lie on the plot's grid, so every reader makes
    /// the same ones.
    #[wasm_bindgen(js_name = setGrid)]
    pub fn set_grid(&mut self, offset: f64) {
        self.live.shift = offset.round().rem_euclid(self.live.factor as f64) as u64;
    }

    /// The end of the data: the points that waited for a frame after them, and the last block of rows.
    pub fn finish(&mut self) {
        self.pts.clear();
        self.pair.flush(&mut self.pts);
        self.take_points();
        self.starts.end();
        self.live.flush(&mut self.live_out);
        self.rec.flush(&mut self.rec_out);
    }

    /// Raw bytes from the unit's stream (any chunk size).
    pub fn feed(&mut self, bytes: &[u8]) {
        self.dec.feed(bytes);
        while let Some(f) = self.dec.next_frame() {
            self.pts.clear();
            if self.watch.line.is_some() {
                self.watch.frame(&f, self.pair.data_time(&f.hdr));
            }
            if let Some(w) = &mut self.timed {
                w.missing(f.hdr.seq, self.pair.frame_time(&f.hdr).0);
                w.frame(&f, self.pair.data_time(&f.hdr));
            }
            // The points come one frame later, their time is known now.
            let (first, data) = self.pair.frame_time(&f.hdr);
            self.pair.push_frame(&f, &mut self.pts);
            for s in self.pair.take_own() {
                self.starts.block(s);
            }
            if f.hdr.count > 0 {
                let m = (f.hdr.seq, first);
                self.first.get_or_insert(m);
                if self.seqs.len() == SEQ_KEEP {
                    self.seqs.pop_front();
                }
                self.seqs.push_back(m);
                if self.places.len() == PLACE_KEEP {
                    self.places.pop_front();
                }
                self.places.push_back((f.hdr.run, f.hdr.first, f.hdr.count as u32, data, pa_dsp::SPS_CHANNEL as f64 / f.hdr.sps.max(1) as f64));
            }
            self.take_points();
        }
    }

    /// Reduced live rows into `out` (ROW numbers each). Returns rows written; the rest wait for the next call.
    #[wasm_bindgen(js_name = takeLive)]
    pub fn take_live(&mut self, out: &js_sys::Float64Array) -> usize {
        drain(&mut self.live_out, &mut self.rows, out)
    }

    /// Watch logic line `line` for edges, -1 none.
    #[wasm_bindgen(js_name = watchLine)]
    pub fn watch_line(&mut self, line: i32) {
        self.watch = Edges { line: u8::try_from(line).ok().filter(|l| *l < 8), ..Default::default() };
    }

    /// Edges of the watched line since the last call: the sample, negative for a fall.
    #[wasm_bindgen(js_name = takeEdges)]
    pub fn take_edges(&mut self) -> Vec<f64> {
        std::mem::take(&mut self.watch.out)
    }

    /// Watch for a time (lasting.rs). `src`: 0 current, 1 voltage, 2 power, 10 to 17 a logic line, -1 none. `kind`: 0 held
    /// longer than `seconds`, 1 over before, 2 no pulse within. `high`: a pulse is over the level.
    #[wasm_bindgen(js_name = watchTime)]
    pub fn watch_time(&mut self, src: i32, kind: u32, high: bool, level: f64, hyst: f64, seconds: f64) {
        let kind = [Kind::Longer, Kind::Shorter, Kind::Missing].get(kind as usize).copied();
        let src = match src {
            0 => Some(Source::Amps),
            1 => Some(Source::Volts),
            2 => Some(Source::Watts),
            10..=17 => Some(Source::Line(src as u8 - 10)),
            _ => None,
        };
        self.timed = src.zip(kind).map(|(s, k)| Lasting::new(s, k, high, level, hyst, seconds * pa_dsp::SPS_CHANNEL as f64));
    }

    /// Samples at which the watched time was broken, since the last call.
    #[wasm_bindgen(js_name = takeTimed)]
    pub fn take_timed(&mut self) -> Vec<f64> {
        self.timed.as_mut().map(|w| std::mem::take(&mut w.out)).unwrap_or_default()
    }

    /// Charges of the unit's own capacitor since the last call: first and last sample of each, told a little after it is over.
    #[wasm_bindgen(js_name = takeOwn)]
    pub fn take_own(&mut self) -> Vec<f64> {
        self.starts.take().iter().flat_map(|s| [s.0 as f64, s.1 as f64]).collect()
    }

    /// Switchings of the relays since the last call, 3 numbers each: the sample, the state from then on and what changed, 1 the output
    /// relay, 2 the discharge relay.
    #[wasm_bindgen(js_name = takeRelays)]
    pub fn take_relays(&mut self) -> Vec<f64> {
        self.pair.take_relays().iter().flat_map(|r| [r.0 as f64, (r.1 >> 14) as f64, (r.2 >> 14) as f64]).collect()
    }

    /// The current as measured, nothing taken off for the unit's own capacitor or a change of range. Before the first bytes.
    #[wasm_bindgen(js_name = setPlain)]
    pub fn set_plain(&mut self, on: bool) {
        self.pair.plain = on;
    }

    /// The load alone: the current of the capacitors on OUT+ is off LOW and MID too. `more`: what is connected beside the unit's own, F.
    #[wasm_bindgen(js_name = setAlone)]
    pub fn set_alone(&mut self, on: bool, more: f64) {
        self.pair.alone(on.then_some(more));
    }

    /// Turn recording rows on or off. Off drops rows not yet taken.
    #[wasm_bindgen(js_name = setRecord)]
    pub fn set_record(&mut self, on: bool) {
        self.rec_on = on;
        if !on {
            self.rec_out.clear();
        }
    }

    /// Reduced recording rows, same layout.
    #[wasm_bindgen(js_name = takeRecord)]
    pub fn take_record(&mut self, out: &js_sys::Float64Array) -> usize {
        drain(&mut self.rec_out, &mut self.rows, out)
    }

    /// Loss counters: frames, idle, good, bad, lost, resync, seqGap, valid, drop, blank.
    pub fn counters(&self, out: &mut [f64]) {
        let c = self.dec.counters;
        let v = [c.frames, c.idle, c.good, c.bad, c.lost, c.resync, c.seq_gap, c.valid, c.drop, c.blank];
        for (o, x) in out.iter_mut().zip(v) {
            *o = x as f64;
        }
    }

    /// Totals over every raw sample: amps mean, min, max, sd; volts mean; coulombs; joules; gap points; then
    /// watts mean (exact mean of v*i), valid samples, watts min, watts max, volts min, volts max, volts rms, watts rms.
    pub fn totals(&self, out: &mut [f64]) {
        let (a, p, vs) = (&self.stats_a, &self.stats_p, &self.stats_v);
        let v = [a.mean(), a.min, a.max, a.sd(), vs.mean(), self.integ.coulombs(), self.integ.joules(), a.gaps as f64,
            p.mean(), a.n as f64, p.min, p.max, vs.min, vs.max, vs.rms(), p.rms()];
        for (o, x) in out.iter_mut().zip(v) {
            *o = x;
        }
    }

    /// Turn the totals on or off. The live and recording rows keep every sample.
    #[wasm_bindgen(js_name = setCounting)]
    pub fn set_counting(&mut self, on: bool) {
        self.counting = on;
    }

    /// Clear stats and totals (Reset energy). Counters keep counting.
    #[wasm_bindgen(js_name = resetTotals)]
    pub fn reset_totals(&mut self) {
        self.stats_a = Stats::default();
        self.stats_v = Stats::default();
        self.stats_p = Stats::default();
        self.integ = Integrator::default();
    }

    /// Time in seconds of the frame with this sequence number, NaN when it is no longer kept.
    #[wasm_bindgen(js_name = seqTime)]
    pub fn seq_time(&self, seq: u32) -> f64 {
        self.seqs.iter().rev().find(|m| m.0 == seq).map_or(f64::NAN, |m| m.1 as f64 / pa_dsp::SPS_CHANNEL as f64)
    }

    /// Time in seconds of a sample number of the unit in one of its runs, NaN when its frame is not here.
    #[wasm_bindgen(js_name = placeTime)]
    pub fn place_time(&self, run: u32, at: u32) -> f64 {
        let p = self.places.iter().rev().find(|p| p.0 == run && at.wrapping_sub(p.1) < p.2);
        p.map_or(f64::NAN, |p| (p.3 as f64 + at.wrapping_sub(p.1) as f64 * p.4) / pa_dsp::SPS_CHANNEL as f64)
    }

    /// Time in seconds of the end of the newest frame taken in. The rows can be some frames behind it.
    pub fn arrived(&self) -> f64 {
        self.pair.position().1 as f64 / pa_dsp::pair::POINT as f64 / pa_dsp::SPS_CHANNEL as f64
    }

    /// Where the next frame starts, as `Lab::place`: run, position, bytes not read yet. Run -1 before any frame.
    pub fn place(&self, out: &mut [f64]) {
        let (run, agg) = self.pair.position();
        for (o, v) in out.iter_mut().zip([run.map_or(-1.0, |r| r as f64), agg as f64, self.dec.waiting() as f64]) {
            *o = v;
        }
    }

    /// Sequence number of the first frame decoded, -1 before any.
    #[wasm_bindgen(js_name = firstSeq)]
    pub fn first_seq(&self) -> f64 {
        self.first.map_or(-1.0, |m| m.0 as f64)
    }

    /// Time in seconds of the first frame decoded.
    #[wasm_bindgen(js_name = firstTime)]
    pub fn first_time(&self) -> f64 {
        self.first.map_or(f64::NAN, |m| m.1 as f64 / pa_dsp::SPS_CHANNEL as f64)
    }

    /// True until the unit's calibration record is loaded: readings are uncorrected.
    pub fn uncorrected(&self) -> bool {
        !self.pair.conv.cal.corrected
    }
}

/// Gap points of a row, negative when all of them miss only the current: the row's voltage is good.
fn gaps(b: &Block) -> f64 {
    let g = b.gaps as f64 + b.more as f64;
    if b.v_only > 0 && b.v_only == b.gaps {
        -g
    } else if b.gaps == 0 || b.lost > 0 {
        g
    } else if b.cause == Some(Cause::Skipped) {
        g + SKIPPED
    } else {
        g + NOT_MEASURED
    }
}

/// The current range of a row. Without any value and without a gap: why there is none.
fn range(b: &Block) -> f64 {
    match b.cause {
        Some(c) if b.ok == 0 && b.gaps == 0 => if c == Cause::Skipped { -2.0 } else { -1.0 },
        _ => b.range as f64,
    }
}

/// Only the rows there are go over: a `&mut [f64]` copied the whole buffer in and out, a sixth of the live engine's time.
fn drain(q: &mut Vec<Block>, rows: &mut Vec<f64>, out: &js_sys::Float64Array) -> usize {
    let n = (out.length() as usize / ROW).min(q.len());
    if n == 0 {
        return 0;
    }
    rows.clear();
    for b in q.drain(..n) {
        rows.extend_from_slice(&[b.t as f64, b.amps, b.amps_min, b.amps_max, b.volts, b.volts_min, b.volts_max, gaps(&b), range(&b), b.watts, b.watts_min, b.watts_max, b.ok as f64,
            b.lost as f64 + b.more as f64, b.skipped as f64, b.unmeasured as f64, b.fill_a, b.fill_w]);
    }
    out.subarray(0, (n * ROW) as u32).copy_from(rows);
    n
}

#[cfg(test)]
mod tests {
    use super::*;
    use pa_proto::{encode_frame, Header};

    /// A pulse on the trigger port comes as a sample number. Behind lost samples it lies where that sample is, not where the hole began.
    #[test]
    fn a_sample_number_behind_lost_samples_has_its_time() {
        for sps in [800_000u32, 1_000_000] {
            let mut p = Processor::new(400_000, 0, 400_000, 0);
            let n = 2048u32;
            let fl: Vec<u8> = (0..n).map(|k| if k % 2 == 1 { 3 } else { 0 }).collect();
            for (seq, first, lost) in [(0, 0, 0), (1, n, 0), (2, 12 * n, 10 * n)] {
                p.feed(&encode_frame(&Header { seq, run: 1, first, lost_gap: lost, sps, ..Default::default() }, &[30_000; 2048], &fl));
            }
            for at in [100u32, n + 100, 12 * n + 100] {
                let want = at as f64 / sps as f64;
                assert!((p.place_time(1, at) - want).abs() < 1e-5, "{sps}, sample {at}: {} s, it is at {want}", p.place_time(1, at));
            }
        }
    }
}
