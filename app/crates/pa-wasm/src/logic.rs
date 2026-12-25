//! The logic lines of a stream or a recording, kept with their decoder (pa-dsp logic). The lab worker feeds only what
//! is new and asks for columns, decoded bytes and levels.

use pa_dsp::logic::{spi::Setup, uart::Parity, uart::Shape, Config, Logic, LOST, NONE};
use pa_dsp::pair::{frame_time, logic_points, lost_time, POINT};
use pa_dsp::{Pairer, SPS_CHANNEL};
use pa_proto::Decoder;
use wasm_bindgen::prelude::*;

/// Numbers per decoded item: start, end, kind, lane, value, errors. Bit 7 of the errors: the first of an SPI transfer.
const ITEM: usize = 6;

#[wasm_bindgen]
pub struct LogicLab {
    dec: Decoder,
    pair: Pairer,
    align: Option<i64>,
    shift: i64,
    seq: Option<u32>,
    log: Logic,
    /// Run of the unit the lines belong to, and how many were seen.
    run: Option<u32>,
    runs: u32,
    live: bool,
}

#[wasm_bindgen]
impl LogicLab {
    /// Holds at most `max` changes of the lines.
    #[wasm_bindgen(constructor)]
    pub fn new(max: usize) -> LogicLab {
        LogicLab {
            dec: Decoder::new(), pair: Pairer::default(), align: None, shift: 0, seq: None,
            log: Logic::new(SPS_CHANNEL as f64, max), run: None, runs: 0, live: false,
        }
    }

    /// Forget everything held.
    pub fn clear(&mut self) {
        self.log.clear();
        self.run = None;
        self.runs = 0;
    }

    /// The next bytes start at a frame of their own: what follows lines up by its time.
    pub fn begin(&mut self) {
        self.dec = Decoder::new();
        self.pair = Pairer::default();
        self.align = None;
        self.shift = 0;
        self.seq = None;
        self.live = false;
    }
    /// The first point of the bytes is stream sample `at`.
    #[wasm_bindgen(js_name = alignFirst)]
    pub fn align_first(&mut self, at: f64) {
        self.align = Some(at as i64);
        self.live = true;
    }
    /// Samples to add to the time of the bytes.
    #[wasm_bindgen(js_name = setShift)]
    pub fn set_shift(&mut self, s: f64) {
        self.shift = s as i64;
    }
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

    /// Stream bytes. Frames before sample `lo` or already held are passed over. True once `hi` is reached.
    pub fn feed(&mut self, bytes: &[u8], lo: f64, hi: f64) -> bool {
        self.dec.feed(bytes);
        let (lo, hi) = (lo as i64, if hi.is_finite() { hi as i64 } else { i64::MAX });
        let mut over = false;
        while let Some(f) = self.dec.next_frame() {
            let hole = self.seq.is_some_and(|s| f.hdr.seq != s.wrapping_add(1)) && f.hdr.lost_gap == 0;
            self.seq = Some(f.hdr.seq);
            let ((first, data), from) = (self.pair.frame_time(&f.hdr), self.pair.data_time(&f.hdr));
            self.pair.skip_frame(&f);
            let pairs = f.hdr.count as usize / 2;
            let n = ((from + frame_time(&f) - lost_time(&f.hdr)) / POINT - data) as i64;
            if pairs == 0 {
                continue;
            }
            let at = self.align.take();
            if let Some(at) = at {
                self.shift = at - first as i64;
            }
            if self.run.replace(f.hdr.run) != Some(f.hdr.run) {
                // The unit started again: its time starts at 0.
                self.runs += 1;
                self.log.clear();
                if self.live && at.is_none() {
                    self.shift = 0;
                }
            }
            let t = data as i64 + self.shift;
            if t >= hi {
                over = true;
                break;
            }
            let held = if self.log.track.is_empty() { t } else { self.log.track.end() };
            if t + n <= lo || held >= t + n {
                continue;
            }
            if hole {
                self.log.track.hole();
            }
            // One byte a point; in a pause of the unit's ADC the lines are not known.
            let (mut at, end) = (held, t + n);
            let (mut run, mut run_at) = (Vec::with_capacity(f.logic.len()), at);
            for (p, b) in logic_points(&f, from) {
                let p = p as i64 + self.shift;
                if p < held || p >= end {
                    continue;
                }
                if p > at {
                    if !run.is_empty() {
                        self.log.track.push(run_at, f.hdr.logic_mask(), &run);
                        run.clear();
                    }
                    self.log.track.push_none(at, p - at);
                    at = p;
                }
                if run.is_empty() {
                    run_at = at;
                }
                run.push(b);
                at += 1;
            }
            if !run.is_empty() {
                self.log.track.push(run_at, f.hdr.logic_mask(), &run);
            }
            if at < end {
                self.log.track.push_none(at, end - at);
            }
        }
        self.log.advance();
        over
    }

    /// Forget what is older than sample `t`.
    pub fn prune(&mut self, t: f64) {
        self.log.prune(t as i64);
    }

    /// The decoder: protocol, then its settings. Line -1: not used.
    /// - 1 UART: TX, RX, baud (0: find it), bits, parity (0 none, 1 even, 2 odd), stop bits, inverted
    /// - 2 I2C: SDA, SCL
    /// - 3 SPI: CS, SCK, MISO, MOSI, mode, 1 MSB first, 1 CS active high
    #[wasm_bindgen(js_name = setDecoder)]
    pub fn set_decoder(&mut self, c: &[f64]) -> bool {
        let g = |i: usize| c.get(i).copied().unwrap_or(-1.0);
        let l = |i: usize| (0.0..8.0).contains(&g(i)).then(|| g(i) as u8);
        let cfg = match g(0) as i32 {
            0 => Some(Config::Off),
            1 if l(1).or(l(2)).is_some() && (g(4) == 7.0 || g(4) == 8.0) => Some(Config::Uart {
                tx: l(1), rx: l(2), baud: g(3).max(0.0),
                frame: Shape {
                    bits: g(4) as u32,
                    parity: match g(5) as i32 { 1 => Parity::Even, 2 => Parity::Odd, _ => Parity::None },
                    stop: (g(6) as u32).clamp(1, 2),
                    inverted: g(7) > 0.0,
                },
            }),
            2 => l(1).zip(l(2)).filter(|(a, b)| a != b).map(|(sda, scl)| Config::I2c { sda, scl }),
            3 => l(2).filter(|_| l(3).or(l(4)).is_some()).map(|sck| Config::Spi {
                cs: l(1), sck, miso: l(3), mosi: l(4), set: Setup { mode: g(5) as u8 & 3, msb: g(6) > 0.0, cs_high: g(7) > 0.0 },
            }),
            _ => None,
        };
        self.log.set(cfg.unwrap_or(Config::Off));
        cfg.is_some()
    }

    /// First and last sample held, changes held, 1 when the oldest had to go, UART speed, bus clock, single samples left
    /// out, runs of the unit.
    pub fn info(&self, out: &mut [f64]) {
        let t = &self.log.track;
        let v = [t.start() as f64, t.end() as f64, t.changes() as f64, t.full as u8 as f64, self.log.speed(), self.log.clock(),
            self.log.glitches() as f64, self.runs as f64];
        for (o, v) in out.iter_mut().zip(v) {
            *o = v;
        }
    }

    /// Of samples `a` to `b`: with levels, without a logic block, holes, and the lines that were real.
    pub fn have(&self, a: f64, b: f64, out: &mut [f64]) {
        let (mut ok, mut none, mut lost, mut mask) = (0i64, 0i64, 0i64, 0u32);
        self.log.track.span(a as i64, b as i64, |a, b, s| {
            if s & LOST != 0 {
                lost += 1;
            } else if s & NONE != 0 {
                none += b - a;
            } else {
                ok += b - a;
                mask |= s >> 8 & 0xFF;
            }
        });
        for (o, v) in out.iter_mut().zip([ok as f64, none as f64, lost as f64, mask as f64]) {
            *o = v;
        }
    }

    /// Columns for the plot (pa-dsp `Track::columns`).
    pub fn columns(&self, from: f64, per: f64, high: &mut [u8], low: &mut [u8], flag: &mut [u8]) {
        self.log.track.columns(from, per, high, low, flag);
    }
    /// Columns that hold decoded bytes, for a view with more bytes than fit.
    pub fn band(&self, from: f64, per: f64, lane: u8, out: &mut [u8]) {
        self.log.band(from, per, lane, out);
    }
    /// Decoded items between samples `a` and `b`.
    pub fn count(&self, a: f64, b: f64) -> usize {
        self.log.events(a, b).count()
    }
    /// The decoded items from number `skip` on, six numbers each. Returns how many.
    pub fn items(&self, a: f64, b: f64, skip: usize, out: &mut [f64]) -> usize {
        let mut n = 0;
        for (o, e) in out.as_chunks_mut::<ITEM>().0.iter_mut().zip(self.log.events(a, b).skip(skip)) {
            *o = [e.t0, e.t1, e.kind as u8 as f64, e.lane as f64, e.val as f64, (e.err | (e.first as u8) << 7) as f64];
            n += 1;
        }
        n
    }

    /// Share of the time each line was high in steps of `per` samples (pa-dsp `Track::shares`).
    pub fn shares(&self, from: f64, per: f64, out: &mut [f32]) {
        self.log.track.shares(from, per, out);
    }
}
