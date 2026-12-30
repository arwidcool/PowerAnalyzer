//! Lab: the sums of the Math, Measure and Spectrum tabs over raw samples. It reads stream bytes or rows, keeps to the
//! span asked for, sees every gap, and gives plain numbers. Used in a worker of its own (ui engine/lab).

use pa_dsp::formula::{Run, Trace, BLOCK};
use pa_dsp::measure::{Measure, OUT};
use pa_dsp::spectrum::{Hold, Spectrum};
use pa_dsp::pair::{frame_time, Cause, POINT};
use pa_dsp::{Pairer, Point, SPS_CHANNEL};
use pa_proto::Decoder;
use wasm_bindgen::prelude::*;

/// Frames that end this many samples before the span are passed over. The first point of a frame that is read may miss
/// its voltage, so reading starts well before the span.
const AHEAD: i64 = 4000;

#[wasm_bindgen]
pub struct Lab {
    dec: Decoder,
    pair: Pairer,
    pts: Vec<Point>,
    seq: Option<u32>,
    /// Stream sample of the first point, when it is known by its frame number.
    align: Option<f64>,
    shift: i64,
    from: i64,
    lo: i64,
    hi: i64,
    dt: f64,
    /// Next sample expected.
    next: Option<i64>,
    first: i64,
    last: i64,
    valid: u64,
    lost: u64,
    /// Samples in longer runs without a value, not lost.
    none: u64,
    pass: u8,
    /// Runs of the unit in the span: the time starts again with each.
    runs: u32,
    over: bool,
    alone: Option<f64>,
    qi: f64,
    qv: f64,
    traces: Vec<Trace>,
    /// Slots for the formulas: current, voltage, power, and the last two as an integral takes them. `b_q`: of a pause.
    b: Vec<f64>,
    b_q: Vec<bool>,
    b_at: i64,
    measure: Option<Measure>,
    spectrum: Option<(Spectrum, u32)>,
}

#[wasm_bindgen]
impl Lab {
    /// The span `lo` up to `hi` in samples, read from `ahead` samples earlier. `dt`: seconds per sample.
    #[wasm_bindgen(constructor)]
    pub fn new(lo: f64, hi: f64, ahead: f64, dt: f64) -> Lab {
        Lab {
            dec: Decoder::new(), pair: Pairer::default(), pts: Vec::new(), seq: None, align: None, shift: 0,
            from: (lo - ahead) as i64, lo: lo as i64, hi: hi as i64, dt, next: None, first: i64::MAX, last: i64::MIN,
            valid: 0, lost: 0, none: 0, pass: 1, runs: 0, over: false, alone: None, qi: 0.0, qv: 0.0, traces: Vec::new(), b: Vec::new(), b_q: Vec::new(), b_at: 0,
            measure: None, spectrum: None,
        }
    }

    /// A formula as steps (ui state/formula.ts), drawn in `cols` columns. False: it cannot run at this rate.
    #[wasm_bindgen(js_name = addFormula)]
    pub fn add_formula(&mut self, prog: &[f64], cols: usize) -> bool {
        let t = Trace::new(prog, cols, self.dt);
        let ok = t.is_some();
        self.traces.extend(t);
        ok
    }

    /// Measure all three channels. Levels for the share above, NaN: the middle.
    #[wasm_bindgen(js_name = setMeasure)]
    pub fn set_measure(&mut self, amps: f64, volts: f64, watts: f64) {
        self.measure = Some(Measure::new([amps, volts, watts], self.lo, self.hi));
    }

    /// Spectrum of channel 0 current, 1 voltage: segments of `len` samples, `lines` lines from 0.
    /// `window` as in pa-dsp `WINDOWS`. `hold`: 0 mean of the segments, 1 highest, 2 lowest.
    #[wasm_bindgen(js_name = setSpectrum)]
    pub fn set_spectrum(&mut self, channel: u32, len: usize, lines: usize, window: usize, hold: u32) -> bool {
        let hold = [Hold::Mean, Hold::Highest, Hold::Lowest][hold.min(2) as usize];
        self.spectrum = Spectrum::new(len, lines, window, hold).map(|s| (s, channel));
        self.spectrum.is_some()
    }

    /// The first point of the bytes is stream sample `at`.
    #[wasm_bindgen(js_name = alignFirst)]
    pub fn align_first(&mut self, at: f64) {
        self.align = Some(at);
    }

    /// `Processor::set_alone`, for every pass.
    #[wasm_bindgen(js_name = setAlone)]
    pub fn set_alone(&mut self, on: bool, more: f64) {
        self.alone = on.then_some(more);
        self.pair.alone(self.alone);
    }

    /// Samples to add to the time of the bytes.
    #[wasm_bindgen(js_name = setShift)]
    pub fn set_shift(&mut self, s: f64) {
        self.shift = s as i64;
    }

    /// Go on from a place kept with `place`.
    pub fn seek(&mut self, run: u32, agg: f64) {
        self.pair.seek(run, agg as u64);
    }

    /// Where the next frame starts: run, position, bytes not read yet. Run -1 before any frame.
    pub fn place(&self, out: &mut [f64]) {
        let (run, agg) = self.pair.position();
        for (o, v) in out.iter_mut().zip([run.map_or(-1.0, |r| r as f64), agg as f64, self.dec.waiting() as f64]) {
            *o = v;
        }
    }

    /// Stream bytes. True once the span has ended.
    pub fn feed(&mut self, bytes: &[u8]) -> bool {
        self.dec.feed(bytes);
        let mut dec = std::mem::take(&mut self.dec);
        let mut pts = std::mem::take(&mut self.pts);
        while !self.over {
            let Some(f) = dec.next_frame() else { break };
            // A missing frame leaves a hole of unknown length unless the unit reported it.
            let hole = self.seq.is_some_and(|s| f.hdr.seq != s.wrapping_add(1)) && f.hdr.lost_gap == 0;
            self.seq = Some(f.hdr.seq);
            if self.align.is_none() {
                let end = ((self.pair.position().1 + frame_time(&f)) / POINT) as i64 + self.shift;
                if self.pair.position().0 == Some(f.hdr.run) && end < self.from - AHEAD {
                    self.pair.skip_frame(&f);
                    continue;
                }
            }
            pts.clear();
            if self.pass == 1 && self.pair.position().0 != Some(f.hdr.run) {
                self.runs += 1;
            }
            if hole {
                self.pair.flush(&mut pts);
                self.take(&mut pts);
                self.hole(1);
            }
            self.pair.push_frame(&f, &mut pts);
            if let (Some(at), Some(p)) = (self.align, pts.first()) {
                self.shift = at as i64 - p.t as i64;
                self.align = None;
            }
            self.take(&mut pts);
        }
        self.dec = dec;
        self.pts = pts;
        self.over
    }

    fn take(&mut self, pts: &mut Vec<Point>) {
        if !self.over {
            for p in pts.iter() {
                let k = p.t as i64 + self.shift;
                if k >= self.hi {
                    self.over = true;
                    break;
                }
                if k >= self.from && !p.ok && (p.skip || p.v_only || p.cause != Cause::Lost) {
                    self.skip(k, p.skip.then_some([p.amps, p.volts, p.watts]));
                } else if k >= self.from {
                    let w = p.amps * p.volts;
                    self.point(k, [p.amps, p.volts, w, p.amps, w], p.ok, p.range);
                }
            }
        }
        pts.clear();
    }

    /// Rows in place of bytes: sample numbers, current, voltage, power, 1 for a good row (0 lost, 2 a pause, 3 longer without
    /// a value, not lost), range. `ic`, `pc`: current and power for charge and energy, the pauses in the row counted in.
    #[allow(clippy::too_many_arguments)]
    pub fn rows(&mut self, k: &[f64], i: &[f64], v: &[f64], p: &[f64], ok: &[u8], range: &[i8], ic: &[f64], pc: &[f64]) {
        for j in 0..k.len() {
            let n = k[j] as i64;
            if n >= self.hi {
                self.over = true;
                return;
            }
            if n >= self.from && ok[j] >= 2 {
                self.skip(n, (ok[j] == 2).then_some([ic[j], v[j], pc[j]]));
            } else if n >= self.from {
                self.point(n, [i[j], v[j], p[j], ic[j], pc[j]], ok[j] == 1, range[j].max(0) as u8);
            }
        }
    }

    /// The end of the data. True: feed the same data once more for the next pass.
    pub fn finish(&mut self) -> bool {
        let mut pts = std::mem::take(&mut self.pts);
        pts.clear();
        self.pair.flush(&mut pts);
        if let (Some(at), Some(p)) = (self.align, pts.first()) {
            self.shift = at as i64 - p.t as i64;
            self.align = None;
        }
        self.take(&mut pts);
        self.pts = pts;
        self.flush();
        let conv = self.pair.conv;
        self.qv = conv.volts(1) - conv.volts(0);
        let q = [self.qi, self.qv, self.qi * self.measure.as_ref().map_or(0.0, |m| m.ch[1].max.abs())];
        let more = self.measure.as_mut().is_some_and(|m| m.next(q));
        if more {
            self.pass += 1;
            self.dec = Decoder::new();
            self.pair = Pairer::default();
            self.pair.alone(self.alone);
            self.seq = None;
            self.next = None;
            self.over = false;
        }
        more
    }

    /// First and last sample read in the span, good samples, lost samples, runs, samples not measured in longer runs.
    pub fn covered(&self, out: &mut [f64]) {
        let (a, b) = if self.valid > 0 { (self.first as f64, self.last as f64) } else { (f64::NAN, f64::NAN) };
        for (o, v) in out.iter_mut().zip([a, b, self.valid as f64, self.lost as f64, self.runs as f64, self.none as f64]) {
            *o = v;
        }
    }

    /// Formula `n`: columns min and max, and last value, mean, min, max, values, samples without a value.
    #[wasm_bindgen(js_name = formula)]
    pub fn formula_out(&self, n: usize, mn: &mut [f64], mx: &mut [f64], figures: &mut [f64]) {
        let Some(t) = self.traces.get(n) else { return };
        for (o, v) in mn.iter_mut().zip(&t.mn) {
            *o = *v;
        }
        for (o, v) in mx.iter_mut().zip(&t.mx) {
            *o = *v;
        }
        // The value at the right edge; a formula without a value there gives none.
        let last = if t.last_k == self.last { t.last } else { f64::NAN };
        for (o, v) in figures.iter_mut().zip([last, t.mean(), t.min, t.max, t.n as f64, t.bad as f64]) {
            *o = v;
        }
    }

    /// Measurements: MEASURE_OUT numbers for each of current, voltage and power (pa-dsp measure.rs).
    #[wasm_bindgen(js_name = measureOut)]
    pub fn measure_out(&self, out: &mut [f64]) {
        if let Some(m) = &self.measure {
            m.out(self.dt, out);
        }
    }

    #[wasm_bindgen(js_name = measureSize)]
    pub fn measure_size() -> usize {
        3 * OUT
    }

    /// RMS per line. `info`: segments averaged, samples used, noise width in lines, single samples filled in.
    #[wasm_bindgen(js_name = spectrumOut)]
    pub fn spectrum_out(&self, out: &mut [f64], info: &mut [f64]) -> usize {
        let Some((s, _)) = &self.spectrum else { return 0 };
        for (o, v) in info.iter_mut().zip([s.segments as f64, s.used as f64, s.noise, s.filled as f64]) {
            *o = v;
        }
        s.rms(out)
    }
}

impl Lab {
    /// A slot the unit used for something else: no value, nothing lost. `fill`: a short one, with what it counts for charge
    /// and energy. The formulas go on over it. Measure and the spectrum need samples in a row.
    fn skip(&mut self, k: i64, fill: Option<[f64; 3]>) {
        if let Some(n) = self.next.filter(|n| *n < k) {
            self.hole((k - n.max(self.lo)).max(0) as u64);
        }
        self.next = Some(k + 1);
        if let Some([i, v, p]) = fill {
            if let Some(m) = &mut self.measure {
                m.gap(0);
            }
            // One raw sample left out does not end a spectrum segment, a second one in a row does (spectrum.rs).
            if let Some((s, _)) = self.spectrum.as_mut().filter(|_| k >= self.lo) {
                if self.dt < 1.5 / SPS_CHANNEL as f64 { s.miss() } else { s.gap() }
            }
            self.keep(k, [i, v, p, i, p], true);
            return;
        }
        self.hole(0);
        if k >= self.lo && self.pass == 1 {
            self.none += 1;
            if let Some(m) = &mut self.measure {
                m.blind();
            }
        }
    }

    fn hole(&mut self, lost: u64) {
        self.flush();
        let inside = self.next.is_some_and(|n| n > self.lo && n < self.hi);
        if self.pass == 1 && inside {
            self.lost += lost;
        }
        for t in &mut self.traces {
            t.gap();
        }
        if let Some(m) = &mut self.measure {
            m.gap(if inside { lost } else { 0 });
        }
        if let Some((s, _)) = &mut self.spectrum {
            s.gap();
        }
    }

    fn point(&mut self, k: i64, x: [f64; 5], ok: bool, range: u8) {
        let [i, v, p, ..] = x;
        if let Some(n) = self.next {
            if k != n {
                self.next = Some(k);
                self.hole((k - n.max(self.lo)).max(0) as u64);
            }
        }
        self.next = Some(k + 1);
        if !ok {
            // The very first point has no voltage yet: only a hole once the span has begun.
            self.hole(1);
            return;
        }
        if k >= self.lo {
            if self.pass == 1 {
                self.valid += 1;
                self.first = self.first.min(k);
                self.last = self.last.max(k);
                let g = self.pair.conv.cal.gain_v_per_a[(range as usize).min(2)];
                self.qi = self.qi.max(self.pair.conv.cal.vref_uv * 1e-6 / 65536.0 / g);
            }
            if let Some(m) = &mut self.measure {
                m.push(k, [i, v, p]);
            }
            if let Some((s, c)) = &mut self.spectrum {
                s.push(if *c == 1 { v } else { i });
            }
        }
        self.keep(k, x, false);
    }

    fn keep(&mut self, k: i64, x: [f64; 5], quiet: bool) {
        if self.traces.is_empty() {
            return;
        }
        if self.b.is_empty() {
            self.b_at = k;
        }
        self.b.extend_from_slice(&x);
        self.b_q.push(quiet);
        if self.b_q.len() == BLOCK {
            self.flush();
        }
    }

    fn flush(&mut self) {
        let n = self.b_q.len();
        if n == 0 {
            return;
        }
        let mut c = [[0.0; BLOCK]; 5];
        for (j, r) in self.b.as_chunks::<5>().0.iter().enumerate() {
            for (c, x) in c.iter_mut().zip(r) {
                c[j] = *x;
            }
        }
        let run = Run { i: &c[0][..n], v: &c[1][..n], p: &c[2][..n], ic: &c[3][..n], pc: &c[4][..n], quiet: &self.b_q };
        for t in &mut self.traces {
            t.block(self.b_at, run, self.lo, self.hi);
        }
        self.b.clear();
        self.b_q.clear();
    }
}

/// Raw samples per second and channel.
#[wasm_bindgen(js_name = labRate)]
pub fn lab_rate() -> u32 {
    SPS_CHANNEL
}
