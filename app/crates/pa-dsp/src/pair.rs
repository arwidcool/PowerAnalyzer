//! Interleaved stream (current and voltage alternating, 800 kSPS aggregate) to time-aligned points at 400 kSPS.
//!
//! A point is emitted for every valid current sample, with the newest valid voltage. Samples that are not valid
//! (drop, blank) or lost (lostGap) become gap points: they keep their time slot and carry `ok = false`, so every
//! later stage sees the hole.
//!
//! The capacitor on OUT+ sits behind the shunt, so while OUT+ moves its C dV/dt is in the current. The unit marks those
//! frames and sends C. `Slope` takes it off each sample, from the voltage samples around it. For that such a frame is
//! held until the next one is here: 2.56 ms.
//!
//! While the unit marks that OUT+ is not at the posts (`F_AWAY`), points have 0 V and 0 A, as `MEAS?` has:
//! the relay is open, what flows goes into the capacitor behind it. The capacitor's part still uses OUT+. Lost samples stay lost.
//!
//! The unit sends its correction in turns, all of it within 17 frames. Data that starts anywhere (a crop, a trigger, a new
//! view) waits for the whole of it, then every frame from the first on is converted with it.

use crate::convert::Converter;
use crate::edge::Edge;
use crate::kick::Kick;
use crate::lowmid::LowMid;
use crate::order::Order;
use crate::slope::{share, Slope};
use pa_proto::{Channel, Frame, SampleState, F_AWAY, F_CORR, F_MOVE, LAG_FIXED, LAG_OPEN, LAG_START};

/// Why a point has no value.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Cause {
    /// The sample never came.
    #[default]
    Lost,
    /// The unit skipped it while it set the output voltage.
    Skipped,
    /// The unit measured something else: a range change, its own zero or supply check.
    Unmeasured,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Point {
    /// Time index at 400 kSPS since the run started.
    pub t: u64,
    pub amps: f64,
    pub volts: f64,
    /// 0 LOW, 1 MID, 2 HIGH.
    pub range: u8,
    /// False for a gap: lost, dropped, blanked, or no current value while the output moved. Values are then not to be used.
    pub ok: bool,
    /// With `ok` false: the unit measured something else in this slot (a range change, its own zero or supply check).
    /// Nothing was lost, so it is no gap. It has no value of its own: `amps`, `volts` and `watts` are the means of the
    /// valid points before and after the pause, for charge and energy only.
    pub skip: bool,
    /// With `ok` false: the unit has no value for the current now, the voltage is good. Missing from charge and energy.
    pub v_only: bool,
    /// With `ok` false: why.
    pub cause: Cause,
    /// A start before the relay has contact: a value of the unit's own capacitor, no part of the totals.
    pub own: bool,
    /// With `skip`: the power for the energy. Else 0, the power is `amps` times `volts`.
    pub watts: f64,
}

/// LOW reads nothing under -12.5 uA raw, MID under -1.25 mA: near it the code says only "at the end". 4.08 mV of 2.5 V.
const RANGE_END: u16 = 107;

/// Time in the stream counts in 0.25 us, so both sample orders are exact: a point is 10, a slot 5 or 4.
pub const POINT: u64 = 10;
/// Header `sps` of the order with two current readings a point.
const SPS_NEW: u32 = 1_000_000;
/// Length of a slot in that time.
pub struct Slot(pub u64);
impl Slot {
    pub fn of(h: &pa_proto::Header) -> Self {
        Slot(if h.sps == SPS_NEW { 4 } else { 5 })
    }
}

/// Frames that wait for the unit's whole correction at most. All of it is sent within 17.
const WAIT_MAX: usize = 40;

/// A longer run of slots without a value is a gap from its first slot on, whatever the reason: 100 us.
pub(crate) const SKIP_MAX: u32 = 40;

/// A longer hole gives no point each: its middle is left out in steps of 0.1 s, a whole
/// number of rows at every rate of the app, and the times go on after it.
pub const HOLE_STEP: u64 = crate::SPS_CHANNEL as u64 / 10;
const HOLE_MAX: u64 = 2 * HOLE_STEP;

/// The unit writes its DAC over the ADC's bus: no samples for 4 or 6 slots, 4.39 on average, then `DROPS` samples dropped.
/// The stream does not say which [V] 26.438. Taken from the number of the sample, so every reader gets the same time.
fn pause_slots(sample: u32) -> u64 {
    if sample / 76 % 41 * 8 % 41 > 32 { 6 } else { 4 }
}
const DROPS: usize = 3;

/// Why a sample in this state gives no value. One with a state not known here counts as lost.
pub(crate) fn cause_of(st: SampleState) -> Cause {
    match st {
        SampleState::Drop => Cause::Skipped,
        SampleState::Blank | SampleState::Valid => Cause::Unmeasured,
        SampleState::Unknown => Cause::Lost,
    }
}

fn dropped(fl: u8) -> bool {
    SampleState::from_flag(fl) == SampleState::Drop
}

/// Time of the pause before sample `k` of a frame.
pub fn pause_before(h: &pa_proto::Header, flags: &[u8], k: usize) -> u64 {
    if h.sps == SPS_NEW {
        // Bits 7, 6 and 3: whole microseconds the clock ran on before this sample. After a 7 the rest is in the bits of
        // the samples right behind it, in the next frame too: that part stays there.
        let ran = |k: usize| ((flags[k] >> 5 & 6) | (flags[k] >> 3 & 1)) as u64;
        if k > 0 && ran(k - 1) == 7 {
            return 0;
        }
        let (mut us, mut j) = (ran(k), k);
        while ran(j) == 7 && j + 1 < flags.len() {
            j += 1;
            us += ran(j);
        }
        return us * 4;
    }
    pause(h.first, flags, k) * 5
}

/// In slots. Fewer than `DROPS` at its start belong to the frame before.
fn pause(first: u32, flags: &[u8], k: usize) -> u64 {
    let new = dropped(flags[k]) && if k == 0 { flags.len() < DROPS || flags[..DROPS].iter().all(|&f| dropped(f)) } else { !dropped(flags[k - 1]) };
    if new { pause_slots(first.wrapping_add(k as u32)) } else { 0 }
}

/// Time a frame takes: lost samples, its own, and the pauses.
pub fn frame_time(f: &Frame<'_>) -> u64 {
    let (n, slot) = (f.hdr.count as usize, Slot::of(&f.hdr).0);
    lost_time(&f.hdr) + n as u64 * slot + (0..n).map(|k| pause_before(&f.hdr, f.flags, k)).sum::<u64>()
}

/// Time of the samples lost before a frame.
pub fn lost_time(h: &pa_proto::Header) -> u64 {
    let (gap, slot) = (h.lost_gap as u64, Slot::of(h).0);
    (if h.count == 0 && slot == 5 { gap & !1 } else { gap }) * slot
}

/// The logic byte of each point of a frame whose first sample is at `from`: one byte for two samples. None in a pause.
pub fn logic_points(f: &Frame<'_>, from: u64) -> Vec<(u64, u8)> {
    let (slot, mut at, mut out) = (Slot::of(&f.hdr).0, from, Vec::with_capacity(f.logic.len()));
    for (k, b) in f.logic.iter().enumerate() {
        at += pause_before(&f.hdr, f.flags, 2 * k);
        let start = at;
        at += slot + pause_before(&f.hdr, f.flags, 2 * k + 1) + slot;
        // The point with its middle in the time of the two.
        let mut t = (start + POINT / 2 - 1) / POINT;
        while t * POINT + POINT / 2 < at {
            out.push((t, *b));
            t += 1;
        }
    }
    out
}

#[derive(Default)]
pub struct Pairer {
    pub conv: Converter,
    /// Time of the next slot, in 0.25 us.
    pub(crate) agg: u64,
    last_v: Option<f64>,
    /// The newest voltage slot has no valid voltage: the older one is not used in its place.
    v_old: bool,
    /// Why that slot has none.
    v_cause: Cause,
    /// Slots without a value in a row, and which of the two slots of a pair holds the current.
    pub(crate) skips: u32,
    cur_slot: Option<u64>,
    run: Option<u32>,
    pub gap_points: u64,
    /// Points of the newest frame, waiting for the voltage after them.
    pub(crate) held: Vec<Point>,
    seq: Option<u32>,
    held_cap: f64,
    slope: Slope,
    kick: Kick,
    /// The range pins stand still: a change of amplifier is no change of shunt.
    fixed: bool,
    lowmid: LowMid,
    pub(crate) order: Order,
    edge: Edge,
    /// The newest current with a value: time and range.
    newest: Option<(u64, u8)>,
    /// A move is marked in the frame that waits, and in the one just read.
    held_move: bool,
    new_move: bool,
    /// Run and position after the newest frame taken in, waiting ones included.
    at: (Option<u32>, u64),
    /// Frames from the start of the data, until the correction is known: header, codes, flags.
    wait: Vec<(pa_proto::Header, Vec<u8>, Vec<u8>)>,
    scan: Converter,
    pause: Pause,
    /// Points not yet through `pause`, and where in them the data before does not go on.
    raw: Vec<Point>,
    breaks: Vec<usize>,
    /// First and last point of the frames with OUT+ away from the posts, and whether the newest point given is in one.
    away: Vec<(u64, u64)>,
    /// Starts of the output until the set voltage, until taken. `starts`: the part before the relay has contact, for the points
    /// still held.
    own: Vec<(u64, u64)>,
    starts: Vec<(u64, u64)>,
    pub(crate) parts: crate::order::Parts,
    /// Points whose current ran out of the lower end of LOW or MID, in order: more flows back than the range reads.
    pub(crate) below: Vec<u64>,
    was_away: bool,
}

/// Gives the slots of a short pause the mean of their two neighbours. At a hole or an end with one neighbour: that one.
/// Without any, and in a longer pause, they are gaps.
#[derive(Default)]
pub struct Pause {
    left: Option<Point>,
    wait: Vec<Point>,
    long: bool,
}

impl Pause {
    /// The pause is over. Returns the gaps it left.
    fn close(&mut self, right: Option<&Point>, out: &mut Vec<Point>) -> u64 {
        let one = |p: &Point| (p.amps, p.volts, p.amps * p.volts);
        let fill = match (self.left.as_ref().map(one), right.map(one)) {
            (Some(a), Some(b)) => Some(((a.0 + b.0) / 2.0, (a.1 + b.1) / 2.0, (a.2 + b.2) / 2.0)),
            (a, b) => a.or(b),
        };
        let Some((amps, volts, watts)) = fill else { return self.give_up(out) };
        out.extend(self.wait.drain(..).map(|p| Point { amps, volts, watts, ..p }));
        0
    }

    fn give_up(&mut self, out: &mut Vec<Point>) -> u64 {
        let n = self.wait.len() as u64;
        out.extend(self.wait.drain(..).map(|p| Point { skip: false, ..p }));
        n
    }

    pub fn push(&mut self, p: Point, out: &mut Vec<Point>) -> u64 {
        if p.skip {
            self.wait.push(p);
            if self.long || self.wait.len() > SKIP_MAX as usize {
                self.long = true;
                return self.give_up(out);
            }
            return 0;
        }
        // The pause goes on, longer than a short one.
        self.long = !p.ok && !p.v_only && p.cause != Cause::Lost;
        let gaps = if self.long { self.give_up(out) } else { self.close(p.ok.then_some(&p), out) };
        self.left = p.ok.then_some(p);
        out.push(p);
        gaps
    }

    pub fn end(&mut self, out: &mut Vec<Point>) -> u64 {
        let gaps = self.close(None, out);
        *self = Pause::default();
        gaps
    }
}

impl Cause {
    /// Of two reasons in one point.
    pub(crate) fn worse(self, o: Cause) -> Cause {
        if self == Cause::Lost || o == Cause::Lost {
            Cause::Lost
        } else if self == Cause::Skipped || o == Cause::Skipped {
            Cause::Skipped
        } else {
            Cause::Unmeasured
        }
    }
}

impl Pairer {
    pub fn new(conv: Converter) -> Self {
        Pairer { conv, ..Default::default() }
    }

    /// Run and time in the stream, in 0.25 us, of the next frame.
    pub fn position(&self) -> (Option<u32>, u64) {
        self.at
    }

    /// Go on from a position kept earlier.
    pub fn seek(&mut self, run: u32, agg: u64) {
        self.run = Some(run);
        self.agg = agg;
        self.at = (self.run, agg);
        self.last_v = None;
        self.drop_held();
    }

    fn drop_held(&mut self) {
        self.held.clear();
        self.wait.clear();
        self.slope.clear();
        self.kick.clear();
        self.lowmid.clear();
        self.order.clear();
        self.parts.clear();
        self.below.clear();
        self.edge.clear();
        self.newest = None;
        self.away.clear();
        self.was_away = false;
        self.pause = Pause::default();
    }

    /// The points still held, at the end of the data or before a hole.
    pub fn flush(&mut self, out: &mut Vec<Point>) {
        let mut raw = std::mem::take(&mut self.raw);
        self.convert_waiting(&mut raw);
        self.settle();
        self.flush_held(&mut raw);
        self.fill(raw, out);
        self.gap_points += self.pause.end(out);
    }

    fn fill(&mut self, mut raw: Vec<Point>, out: &mut Vec<Point>) {
        let mut breaks = std::mem::take(&mut self.breaks).into_iter().peekable();
        for (k, p) in raw.drain(..).enumerate() {
            while breaks.next_if(|b| *b <= k).is_some() {
                self.gap_points += self.pause.end(out);
            }
            self.gap_points += self.pause.push(p, out);
        }
        if breaks.next().is_some() {
            self.gap_points += self.pause.end(out);
        }
        self.raw = raw;
    }

    fn convert_waiting(&mut self, out: &mut Vec<Point>) {
        if self.wait.is_empty() {
            return;
        }
        self.conv = self.scan;
        for (hdr, codes, flags) in std::mem::take(&mut self.wait) {
            self.convert(&Frame { hdr, codes: &codes, flags: &flags, logic: &[] }, out);
        }
    }

    fn flush_held(&mut self, out: &mut Vec<Point>) {
        let moving = self.held_cap > 0.0 && (self.held_move || self.new_move);
        if let Some((a, b)) = self.kick.time(moving) {
            self.slope.kink(a, b);
        }
        let done = self.kick.take_off(&mut self.held, moving);
        self.lowmid.take_off(&mut self.held, &done);
        let lowmid = &self.lowmid;
        let done = |t: u64| done.contains(&t) || lowmid.has(t);
        if let Some(last) = self.held.last().map(|p| p.t).filter(|_| self.held_cap > 0.0) {
            for (from, to) in self.edge.work(last) {
                self.slope.cut(from, to, true);
            }
        }
        self.slope.walls(self.edge.walls());
        // A move of the output that the unit marks: `Kick` and the long lines only.
        let mut near = Vec::new();
        // But a load that comes on lifts OUT+ by up to 90 mV at the change into HIGH, and the unit marks that as a move too [V] 26.860.
        for p in self.held.iter_mut().filter(|p| p.ok && !done(p.t)) {
            if let Some(v) = self.edge.at(p.t, moving) {
                let g = v * crate::SPS_CHANNEL as f64;
                p.amps -= self.held_cap * share(p.volts, g) * g;
                near.push(p.t);
            }
        }
        self.slope.take_off(&mut self.held, self.held_cap, moving, |t| done(t) || near.binary_search(&t).is_ok());
        if let Some(p) = self.held.first() {
            self.edge.drop_before(p.t);
            self.lowmid.drop_before(p.t);
        }
        self.hand_out(out);
    }

    /// The held points are finished: `volts` was OUT+ until here, from here on it is what the posts have.
    fn hand_out(&mut self, out: &mut Vec<Point>) {
        self.parts.share(&mut self.held);
        // Shown as 0, never as a hole (owner 12-26). The last step: nothing before it takes the 0 for a reading.
        if let Some(last) = self.held.last().map(|p| p.t).filter(|_| !self.below.is_empty()) {
            for p in self.held.iter_mut().filter(|p| p.v_only) {
                if self.below.binary_search(&p.t).is_ok() {
                    (p.amps, p.ok, p.v_only) = (0.0, true, false);
                    self.gap_points -= 1;
                }
            }
            self.below.retain(|&t| t > last);
        }
        if let Some(first) = self.held.first().map(|p| p.t).filter(|_| self.was_away || !self.away.is_empty()) {
            for (k, p) in self.held.iter_mut().enumerate() {
                let away = self.away.iter().any(|a| (a.0..=a.1).contains(&p.t));
                if away {
                    (p.volts, p.amps) = (0.0, 0.0);
                    if !p.ok && !p.skip && p.cause != Cause::Lost {
                        (p.ok, p.v_only) = (true, false);
                        self.gap_points -= 1;
                    }
                }
                // A short pause at the edge gets no mean of the two sides.
                if away != self.was_away {
                    self.breaks.push(out.len() + k);
                }
                self.was_away = away;
            }
            self.away.retain(|a| a.1 >= first);
        }
        if let Some(last) = self.held.last().map(|p| p.t).filter(|_| !self.starts.is_empty()) {
            for p in self.held.iter_mut() {
                p.own = self.starts.iter().any(|s| (s.0..=s.1).contains(&p.t));
            }
            self.starts.retain(|s| s.1 > last);
        }
        out.append(&mut self.held);
    }

    /// First and last point of each start of the output, since the last call: the unit's own capacitor charges to the set
    /// voltage. A start that goes on comes in pieces that touch.
    pub fn take_own(&mut self) -> Vec<(u64, u64)> {
        std::mem::take(&mut self.own)
    }

    /// Times of the frame about to be read: of its first point, lost ones included, and of its first pair of samples.
    pub fn frame_time(&self, h: &pa_proto::Header) -> (u64, u64) {
        let at = if self.at.0 == Some(h.run) { self.at.1 } else { 0 };
        let data = at + lost_time(h);
        (if data - at >= POINT { at / POINT } else { data / POINT }, data / POINT)
    }

    /// Time of the first sample of the frame about to be read, in 0.25 us.
    pub fn data_time(&self, h: &pa_proto::Header) -> u64 {
        (if self.at.0 == Some(h.run) { self.at.1 } else { 0 }) + lost_time(h)
    }

    /// Pass over a frame: only its time counts.
    pub fn skip_frame(&mut self, f: &Frame<'_>) {
        (self.run, self.agg) = self.at;
        if self.run != Some(f.hdr.run) {
            self.run = Some(f.hdr.run);
            self.agg = 0;
        }
        self.last_v = None;
        self.drop_held();
        self.conv.absorb(&f.hdr);
        self.agg += frame_time(f);
        self.at = (self.run, self.agg);
    }

    /// Take in one frame. Appends the points of the frame before it to `out`, less a pause at their end; `flush` gives the
    /// last ones.
    pub fn push_frame(&mut self, f: &Frame<'_>, out: &mut Vec<Point>) {
        let mut raw = std::mem::take(&mut self.raw);
        self.take_in(f, &mut raw);
        self.fill(raw, out);
    }

    fn take_in(&mut self, f: &Frame<'_>, out: &mut Vec<Point>) {
        let h = &f.hdr;
        if self.at.0 != Some(h.run) {
            self.at = (Some(h.run), 0);
        }
        self.at.1 += frame_time(f);
        if self.wait.is_empty() {
            self.scan = self.conv;
        }
        if h.flags & F_CORR != 0 && !self.scan.cal.corrected && self.wait.len() < WAIT_MAX {
            self.scan.absorb(h);
            self.wait.push((*h, f.codes.to_vec(), f.flags.to_vec()));
            if self.scan.cal.corrected {
                self.convert_waiting(out);
            }
            return;
        }
        self.convert_waiting(out);
        self.convert(f, out);
    }

    fn convert(&mut self, f: &Frame<'_>, out: &mut Vec<Point>) {
        self.fixed = f.hdr.lag & LAG_FIXED != 0;
        let hole = self.seq.replace(f.hdr.seq).is_some_and(|s| f.hdr.seq != s.wrapping_add(1));
        if self.run != Some(f.hdr.run) || f.hdr.lost_gap > 0 || hole {
            self.new_move = false;
            self.settle();
            self.flush_held(out);
            self.breaks.push(out.len());
            self.slope.clear();
            self.kick.clear();
            self.lowmid.clear();
            self.edge.clear();
            self.newest = None;
        }
        if self.run != Some(f.hdr.run) {
            self.run = Some(f.hdr.run);
            self.agg = 0;
            self.last_v = None;
            self.below.clear();
            self.parts.clear();
            self.order.clear();
            self.away.clear();
            self.starts.clear();
        }
        let n = f.hdr.count as usize;
        if n == 0 {
            self.agg += frame_time(f); // the time goes on without points: reduce.rs counts them
            return;
        }
        self.conv.absorb(&f.hdr);
        let mut new = Vec::with_capacity(n / 2 + 1);
        let from = self.agg + lost_time(&f.hdr);
        if Slot::of(&f.hdr).0 == 5 {
            self.order.clear();
            self.pairs(f, &mut new);
        } else {
            self.lost_points(&f.hdr, &mut new);
            self.slots(f, &mut new);
        }
        if f.hdr.flags & F_AWAY != 0 {
            self.away.push((from / POINT, self.agg.saturating_sub(1) / POINT));
        }
        if f.hdr.lag & LAG_START != 0 {
            let s = (from / POINT, self.agg.saturating_sub(1) / POINT);
            if f.hdr.lag & LAG_OPEN != 0 {
                self.starts.push(s);
            }
            match self.own.last_mut() {
                Some(l) if s.0 <= l.1 + 2 && s.0 >= l.0 => l.1 = s.1,
                _ => self.own.push(s),
            }
        }
        self.new_move = f.hdr.flags & F_MOVE != 0;
        self.flush_held(out);
        self.held = new;
        self.held_move = self.new_move;
        self.new_move = false;
        self.held_cap = if self.conv.cal.slope { self.conv.cal.cap_f } else { 0.0 };
        if self.held_cap == 0.0 {
            if let (Some(a), Some(b)) = (self.held.first().map(|p| p.t), self.held.last().map(|p| p.t)) {
                self.slope.passed(b);
                self.edge.drop_before(a);
                self.lowmid.drop_before(a);
            }
            self.hand_out(out); // nothing to take off: no reason to wait
        }
    }

    /// The lost points before a frame of the order in order.rs.
    fn lost_points(&mut self, h: &pa_proto::Header, new: &mut Vec<Point>) {
        if h.lost_gap == 0 {
            return; // the point at the edge of two frames is still open
        }
        let from = self.order.next.unwrap_or(self.agg / POINT);
        self.agg += lost_time(h);
        let n = (self.agg / POINT).saturating_sub(from);
        let out_s = n.saturating_sub(HOLE_MAX).div_ceil(HOLE_STEP) * HOLE_STEP;
        for k in 0..n - out_s {
            let t = from + k + if k >= HOLE_STEP / 2 { out_s } else { 0 };
            new.push(Point { t, amps: 0.0, volts: 0.0, range: 0, ok: false, skip: false, v_only: false, cause: Cause::Lost, own: false, watts: 0.0 });
        }
        self.gap_points += n;
        self.order.next = Some(self.agg / POINT).max(self.order.next);
    }

    /// The code says only "at the end of the range".
    pub(crate) fn end_code(&self, ch: Channel, code: u16) -> bool {
        ch != Channel::High && code < RANGE_END && self.conv.cal.corrected
    }

    /// A valid voltage at point `t`, for what the capacitor takes.
    pub(crate) fn voltage(&mut self, t: u64, v: f64) {
        // Without the unit's calibration: that jumps by 2 mV while the voltage stands still [V] 26.414.
        let v = v - self.conv.cal.offset_v;
        self.slope.volt(t, v);
        self.kick.volt(t, v);
        self.edge.volt(t, v);
        self.lowmid.volt(t, v);
    }

    /// The current slot of point `t`: its code, none without a value. `ok`: with a voltage.
    pub(crate) fn current(&mut self, t: u64, range: u8, code: Option<f64>, ok: bool) {
        if self.fixed {
            self.newest = None;
            self.kick.current(t, 2, None);
            self.lowmid.current(t, 2, None);
            return;
        }
        let raw = code.map(|c| (c * 2.5e6 / 65536.0 - 50_080.0) * 0.25e-3);
        self.kick.current(t, range, raw);
        self.lowmid.current(t, range, raw);
        if ok {
            if let Some((from, r)) = self.newest.replace((t, range)).filter(|n| n.1 != range) {
                if range < r {
                    self.slope.cut(from, t, false);
                }
                self.edge.change(from, t, range > r, range == 2);
            }
        }
    }

    /// The order with current and voltage in turns.
    fn pairs(&mut self, f: &Frame<'_>, new: &mut Vec<Point>) {
        let (n, mut agg) = (f.hdr.count as usize, self.agg / 5);
        // Lost samples keep their time: one gap point per lost current slot.
        let lost = f.hdr.lost_gap as u64;
        let mut lost_pts = lost / 2;
        let out_s = lost_pts.saturating_sub(HOLE_MAX).div_ceil(HOLE_STEP) * HOLE_STEP;
        let cut = if out_s > 0 { HOLE_STEP / 2 } else { u64::MAX };
        lost_pts -= out_s;
        for k in 0..lost_pts {
            if k == cut {
                agg += 2 * out_s;
                self.gap_points += out_s;
            }
            new.push(Point { t: agg / 2, amps: 0.0, volts: 0.0, range: 0, ok: false, skip: false, v_only: false, cause: Cause::Lost, own: false, watts: 0.0 });
            agg += 2;
            self.gap_points += 1;
        }
        agg += lost % 2;
        for k in 0..n {
            let fl = f.flags[k];
            let ch = Channel::from_flag(fl);
            let st = SampleState::from_flag(fl);
            let code = f.code(k);
            // A pause has an even number of slots: the sample after it is on the same slot of a pair as its first one.
            let cur = match ch {
                Channel::Volt => 1 - agg % 2,
                Channel::Other(_) => self.cur_slot.unwrap_or(agg % 2),
                _ => agg % 2,
            };
            for _ in 0..pause(f.hdr.first, f.flags, k) {
                if agg % 2 == cur {
                    new.push(Point { t: agg / 2, amps: 0.0, volts: self.last_v.unwrap_or(0.0), range: 0, ok: false, skip: true, v_only: false, cause: Cause::Skipped, own: false, watts: 0.0 });
                }
                agg += 1;
            }
            let (t, slot) = (agg / 2, agg % 2);
            agg += 1;
            match ch {
                Channel::Volt => {
                    self.cur_slot = Some(1 - slot);
                    self.v_old = st != SampleState::Valid;
                    self.v_cause = cause_of(st);
                    if !self.v_old {
                        let v = self.conv.volts(code);
                        self.last_v = Some(v);
                        self.voltage(t, v);
                    }
                }
                Channel::Low | Channel::Mid | Channel::High => {
                    let range = match ch {
                        Channel::Low => 0,
                        Channel::Mid => 1,
                        _ => 2,
                    };
                    let none = self.conv.cal.no_current || self.end_code(ch, code);
                    let ok = st == SampleState::Valid && self.last_v.is_some() && !self.v_old && !none;
                    let amps = self.conv.amps(ch, code, self.last_v.unwrap_or(0.0)).unwrap_or(0.0);
                    self.current(t, range, (st == SampleState::Valid && !none).then_some(code as f64), ok);
                    self.skips = if ok { 0 } else { self.skips + 1 };
                    // Without a voltage of its own a current sample has no partner: nothing lost either.
                    let early = st == SampleState::Valid && (self.last_v.is_none() || self.v_old);
                    // Drops come after the pause of the ADC while the DAC on its bus is set, 3 samples in 100 us of a move.
                    let v_only = st == SampleState::Valid && self.last_v.is_some() && !self.v_old && none;
                    if v_only && !self.conv.cal.no_current {
                        self.below.push(t);
                    }
                    let cause = match st {
                        SampleState::Valid if self.last_v.is_some() && self.v_old => self.v_cause,
                        _ => cause_of(st),
                    };
                    // A lost sample is a gap, however short.
                    let skip = (st != SampleState::Valid || early) && self.skips <= SKIP_MAX && cause != Cause::Lost;
                    if !ok && !skip {
                        self.gap_points += 1;
                    }
                    new.push(Point { t, amps, volts: self.last_v.unwrap_or(0.0), range, ok, skip, v_only, cause, own: false, watts: 0.0 });
                }
                Channel::Other(_) => {
                    if self.cur_slot == Some(slot) {
                        self.skips += 1;
                        let skip = self.skips <= SKIP_MAX;
                        self.gap_points += !skip as u64;
                        new.push(Point { t, amps: 0.0, volts: self.last_v.unwrap_or(0.0), range: 0, ok: false, skip, v_only: false, cause: Cause::Unmeasured, own: false, watts: 0.0 });
                    } else {
                        self.v_old = true;
                        self.v_cause = Cause::Unmeasured;
                    }
                }
            }
        }
        self.agg = agg * 5;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use pa_proto::{encode_frame, Decoder, Header};

    /// A DAC write every 76 slots of the stream is one every 80.4 of the clock: the points keep the time, one for each,
    /// whichever channel a frame starts with. The unit's start with the current.
    #[test]
    fn a_pause_of_the_adc_takes_its_time() {
        for volt_first in [true, false] {
            for every in [76usize, 77] {
                let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
                let n = 2048usize;
                for q in 0..20 {
                    let fl: Vec<u8> = (0..n).map(|k| {
                        let at = q as usize * n + k;
                        (if (at % 2 == 0) == volt_first { 3 } else { 0 }) | if at % every < 3 { 0x10 } else { 0 }
                    }).collect();
                    d.feed(&encode_frame(&Header { seq: q, first: q * n as u32, ..Default::default() }, &vec![30_000u16; n], &fl));
                }
                while let Some(f) = d.next_frame() {
                    p.push_frame(&f, &mut out);
                }
                p.flush(&mut out);
                let slots = 20 * n;
                let want = (slots as f64 + slots.div_ceil(every) as f64 * 4.39) / 2.0;
                let last = out.last().unwrap().t;
                assert!((last as f64 - want).abs() < 4.0 || every == 77, "{last} {want}");
                assert!(out.windows(2).all(|w| w[1].t == w[0].t + 1), "a point is missing or twice, voltage first {volt_first}, every {every}");
                assert_eq!(p.gap_points, 0, "a pause is no gap");
                assert_eq!(p.position().1.div_ceil(POINT), last + 1, "passed over is not the same time");
            }
        }
    }

    /// A start, frames 5 to 8 of 14, the relay open in 5 and 6: told once, only those two are the capacitor's alone, every value as
    /// measured.
    #[test]
    fn a_start_is_told_and_keeps_its_values() {
        let n = 2048usize;
        let run = |mark: bool| {
            let (mut d, mut p, mut out, mut ends) = (Decoder::new(), Pairer::default(), Vec::new(), Vec::new());
            for q in 0..14u32 {
                let codes: Vec<u16> = (0..n).map(|k| if k % 2 == 1 { 20_000 } else { 30_000 + (k % 50) as u16 }).collect();
                let fl: Vec<u8> = (0..n).map(|k| if k % 2 == 1 { 3 } else { 0 }).collect();
                let lag = if mark && (5..9).contains(&q) { LAG_START | if q < 7 { LAG_OPEN } else { 0 } } else { 0 };
                d.feed(&encode_frame(&Header { seq: q, first: q * n as u32, sps: 800_000, lag, ..Default::default() }, &codes, &fl));
            }
            while let Some(f) = d.next_frame() {
                ends.push(p.data_time(&f.hdr) / POINT);
                p.push_frame(&f, &mut out);
            }
            p.flush(&mut out);
            (out, p.take_own(), ends[5], ends[7], ends[9])
        };
        let (a, none, from, open, to) = run(false);
        let (b, own, ..) = run(true);
        assert!(none.is_empty());
        assert_eq!(own, vec![(from, to - 1)]);
        for (x, y) in a.iter().zip(&b) {
            assert_eq!((x.t, x.amps.to_bits(), x.volts.to_bits(), x.ok), (y.t, y.amps.to_bits(), y.volts.to_bits(), y.ok));
            assert_eq!(y.own, y.t >= from && y.t < open, "{}", y.t);
        }
    }

    /// Frames 5 to 8 of 14 marked as away from the posts, in both sample orders, with short pauses at both edges: 0 V in them and
    /// 0 A, nothing else changed. Without the mark: the same points as ever.
    #[test]
    fn away_from_the_posts_is_zero_volts() {
        for new_order in [false, true] {
            let n = 2048usize;
            let run = |mark: bool| {
                let (mut d, mut p, mut out, mut ends) = (Decoder::new(), Pairer::default(), Vec::new(), Vec::new());
                for q in 0..14u32 {
                    let away = (5..9).contains(&q);
                    let volt = |k: usize| if new_order { k % 8 == 3 || k % 8 == 7 } else { k % 2 == 1 };
                    let fl: Vec<u8> = (0..n).map(|k| if volt(k) { 3 } else { 0 } | if k < 6 || k + 6 > n { 0x20 } else { 0 }).collect();
                    let codes: Vec<u16> = (0..n).map(|k| if volt(k) { 20_000 + q as u16 * 100 } else { 30_000 + (k % 50) as u16 }).collect();
                    let flags = if mark && away { F_AWAY } else { 0 };
                    d.feed(&encode_frame(&Header { seq: q, first: q * n as u32, sps: if new_order { SPS_NEW } else { 800_000 }, flags, ..Default::default() }, &codes, &fl));
                }
                while let Some(f) = d.next_frame() {
                    ends.push(p.data_time(&f.hdr) / POINT);
                    p.push_frame(&f, &mut out);
                }
                p.flush(&mut out);
                assert!(p.take_own().is_empty()); // behind the open relay, and no start
                (out, ends[5], ends[9], p.gap_points)
            };
            let (a, from, to, gaps) = run(false);
            let (b, .., gaps_b) = run(true);
            assert_eq!((a.len(), gaps), (b.len(), gaps_b));
            assert!(a.iter().filter(|p| p.ok).all(|p| p.volts > 1.0));
            for (x, y) in a.iter().zip(&b) {
                assert_eq!((x.t, x.range, x.ok, x.skip, x.v_only), (y.t, y.range, y.ok, y.skip, y.v_only));
                // The point on the edge has slots of both frames.
                if y.t >= from && y.t < to {
                    assert!(y.volts == 0.0 && y.watts == 0.0, "{} {}", y.t, y.volts);
                } else if y.t != to {
                    assert!(y.volts > 1.0 && (y.skip || y.volts == x.volts), "{} {} {}", y.t, x.volts, y.volts);
                }
                if y.ok {
                    let away = y.t >= from && y.t < to;
                    assert!(if away { y.amps == 0.0 } else { y.t == to || x.amps.to_bits() == y.amps.to_bits() }, "{}", y.t);
                }
            }
        }
    }

    /// The firmware's `Cal::currentUv`, in its own integers: LOW and MID in nA, HIGH in uA with the knee.
    fn unit_na(r: usize, x: f64, dg: i32, o: i64, cap: i64, knee_ua: i64) -> f64 {
        let lin = |x: i64| x + ((x * dg as i64 + (1 << 23)) >> 24) + o;
        if r < 2 {
            return (lin((x * 1e9).round() as i64) - cap) as f64;
        }
        let c = lin((x * 1e6).round() as i64);
        let k = c.clamp(0, 250_000);
        ((c + knee_ua * (k / 250) / 1000) * 1000 - cap) as f64
    }

    #[test]
    fn unit_correction_gives_the_units_reading() {
        let nom = Converter::default();
        let code_v = 20_000u16;
        let dg = [-335_544i32, 83_886, 167_772];
        let (o, cap, v_uv, knee) = ([-70_250i64, -61_000, -850], 1_234i64, -4_321i32, 2_592i64);
        // what the unit puts in g24, by turn; corrNa is LOW's offset less the capacitor
        let turns = [dg[0], dg[1], dg[2], (o[1] - o[0]) as i32, (o[2] - o[0] / 1000) as i32, knee as i32, 250_000, 0];
        for (r, code_i) in [(0usize, 30_000u16), (1, 30_000), (2, 1_500), (2, 3_000), (2, 40_000)] {
            let mut p = Pairer::default();
            let mut out = Vec::new();
            let mut push = |p: &mut Pairer, seq: u32, corr_na: i32, on: bool| {
                let g24 = if seq & 1 == 1 { v_uv } else { turns[(seq >> 1) as usize & 7] };
                let h = Header { seq, flags: if on { F_CORR } else { 0 } | r as u16, g24, corr_na, ..Default::default() };
                let b = encode_frame(&h, &[code_v, code_i], &[3, r as u8]);
                let mut d = Decoder::new();
                d.feed(&b);
                p.push_frame(&d.next_frame().unwrap(), &mut out);
                p.flush(&mut out);
                *out.last().unwrap()
            };
            let mut q = Point { t: 0, amps: 0.0, volts: 0.0, range: 0, ok: false, skip: false, v_only: false, cause: Cause::Lost, own: false, watts: 0.0 };
            for seq in 0..13u32 {
                assert!(!p.conv.cal.corrected);
                q = push(&mut p, seq, (o[0] - cap) as i32, true);
            }
            assert!(p.conv.cal.corrected && q.ok);
            let x = nom.amps([Channel::Low, Channel::Mid, Channel::High][r], code_i, 5.0).unwrap();
            let want = unit_na(r, x, dg[r], o[r], cap, knee);
            assert!((q.amps * 1e9 - want).abs() < if r == 2 { 6_000.0 } else { 1.1 }, "{r} {code_i}: {} {want}", q.amps * 1e9);
            assert!((q.volts - (nom.volts(code_v) + v_uv as f64 * 1e-6)).abs() < 1e-9);
            // The output moved: no value, never the last one or 0. The next frame reads again.
            assert!(!push(&mut p, 13, i32::MIN, true).ok);
            assert!(p.conv.cal.corrected);
            let q2 = push(&mut p, 14, (o[0] - cap) as i32, true);
            assert!(q2.ok && (q2.amps - q.amps).abs() < 1e-15);
            // A frame that misses it: no value, never a nominal one between corrected ones. The next one reads again.
            assert!(!push(&mut p, 15, 0, false).ok);
            assert!(p.conv.cal.corrected);
            assert!(push(&mut p, 16, (o[0] - cap) as i32, true).ok);
            // Back to firmware that sends none: nominal again after 0.5 s, and labelled so.
            for k in 0..200 {
                assert!(!push(&mut p, 17 + k, 0, false).ok);
            }
            let q3 = push(&mut p, 217, 0, false);
            assert!(!p.conv.cal.corrected && (q3.amps - x).abs() < 1e-15);
        }
    }

    /// More flows back than LOW or MID reads: 0, in time and in charge, never a hole (owner 12-26). The voltage stays. HIGH has no such end.
    #[test]
    fn current_below_the_range_is_zero() {
        for (r, code_i, want) in [(0usize, 40u16, Some(0.0)), (1, 0, Some(0.0)), (0, 2_000, None), (2, 40, None)] {
            let mut p = Pairer::default();
            let mut out = Vec::new();
            let mut d = Decoder::new();
            for seq in 0..40u32 {
                let h = Header { seq, flags: F_CORR | r as u16, ..Default::default() };
                let code = if seq < 20 { 2_000 } else { code_i };
                d.feed(&encode_frame(&h, &[20_000, code], &[3, r as u8]));
                p.push_frame(&d.next_frame().unwrap(), &mut out);
            }
            p.flush(&mut out);
            assert_eq!(out.len(), 40);
            assert!(out[13..].iter().all(|q| q.ok && !q.v_only && q.volts > 1.0), "{r} {code_i}");
            assert_eq!(p.gap_points, out.iter().filter(|q| !q.ok && !q.skip).count() as u64);
            if let Some(w) = want {
                assert!(out[21..].iter().all(|q| q.amps == w), "{r} {code_i}");
            } else {
                assert!(out[21..].iter().all(|q| q.amps != 0.0));
            }
        }
    }

    /// Data that starts just before a step reads the same as data that starts long before it.
    #[test]
    fn a_late_start_knows_the_whole_correction() {
        use pa_proto::F_SLOPE;
        let turns = [83_886, 83_886, 83_886, 9_000, -850, 2_592, 250_000, 47_000];
        let frames: Vec<Vec<u8>> = (0..80u32)
            .map(|seq| {
                let (mut c, mut fl) = (Vec::new(), Vec::new());
                for k in 0..512u32 {
                    // 1 V in 5 ms from frame 60 on
                    let t = (seq * 512 + k) as f64 / 4e5 - 60.0 * 512.0 / 4e5;
                    let v = 5.0 + (t / 5e-3).clamp(0.0, 1.0);
                    c.extend([(v * 0.153976 / 2.5 * 65536.0).round() as u16, 30_000]);
                    fl.extend([3u8, 1]);
                }
                let g24 = if seq & 1 == 1 { -4_321 } else { turns[(seq >> 1) as usize & 7] };
                encode_frame(&Header { seq, flags: F_CORR | F_SLOPE | 1, g24, corr_na: -70_250, ..Default::default() }, &c, &fl)
            })
            .collect();
        let read = |from: usize| {
            let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
            for (k, b) in frames[from..].iter().enumerate() {
                d.feed(b);
                p.push_frame(&d.next_frame().unwrap(), &mut out);
                assert_eq!(p.position().1, (k as u64 + 1) * 512 * POINT);
            }
            p.flush(&mut out);
            assert!(out.iter().enumerate().all(|(k, q)| q.t == k as u64 && q.ok));
            out
        };
        let full = read(0);
        for from in 44..60 {
            let o = read(from);
            assert_eq!(o.len(), (80 - from) * 512);
            let worst = o.iter().zip(&full[from * 512..]).skip(2048).map(|(a, b)| (a.amps - b.amps).abs()).fold(0.0, f64::max);
            assert!(worst < 1e-5, "{from}: {worst}");
        }
    }

    /// MID back to LOW: four slots blanked, OUT+ 5 mV higher after them, a load of 300 uA all the time. It reads 300 uA
    /// everywhere and the change adds no time without a value.
    #[test]
    fn a_load_reads_in_full_across_a_range_change() {
        use pa_proto::F_SLOPE;
        let turns = [0, 0, 0, 0, 0, 0, 250_000, 47_000];
        let amps = |ua: f64, g: f64| ((50_080.0 + ua * g) / 2.5e6 * 65536.0).round() as u16;
        for ua in [0.0, 300.0] {
            let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
            for seq in 0..80u32 {
                let (mut c, mut fl) = (Vec::new(), Vec::new());
                for k in 0..1024u32 {
                    let t = seq * 1024 + k;
                    let (mid, blank) = (t < 60_500, (60_500..60_504).contains(&t));
                    c.extend([if t < 60_502 { 54_449u16 } else { 54_469 }, if mid { amps(ua, 40.0) } else { amps(ua, 4000.0) }]);
                    fl.extend([3u8, if mid { 1 } else { 0 } | if blank { 0x20 } else { 0 }]);
                }
                let g24 = if seq & 1 == 1 { 0 } else { turns[(seq >> 1) as usize & 7] };
                d.feed(&encode_frame(&Header { seq, flags: F_CORR | F_SLOPE | 1, g24, ..Default::default() }, &c, &fl));
                p.push_frame(&d.next_frame().unwrap(), &mut out);
            }
            p.flush(&mut out);
            assert_eq!(p.gap_points, 0);
            assert_eq!(out.iter().filter(|q| !q.ok).count(), 4);
            let worst = out.iter().filter(|q| q.ok).map(|q| (q.amps * 1e6 - ua).abs()).fold(0.0, f64::max);
            // half a code of MID is 0.48 uA
            assert!(worst < 0.6, "{ua}: {worst}");
        }
    }

    /// The unit changes its voltage calibration by 2 mV: no current.
    #[test]
    fn a_new_voltage_calibration_is_no_current() {
        use pa_proto::F_SLOPE;
        let turns = [0, 0, 0, 0, 0, 0, 250_000, 47_000];
        let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
        for seq in 0..80u32 {
            let g24 = if seq & 1 == 0 { turns[(seq >> 1) as usize & 7] } else if seq < 50 { -19_920 } else { -17_895 };
            let (c, fl) = ([20_000u16, 30_000].repeat(1024), [3u8, 0].repeat(1024));
            d.feed(&encode_frame(&Header { seq, flags: F_CORR | F_SLOPE, g24, ..Default::default() }, &c, &fl));
            p.push_frame(&d.next_frame().unwrap(), &mut out);
        }
        p.flush(&mut out);
        let (lo, hi) = out.iter().filter(|q| q.ok).fold((f64::MAX, f64::MIN), |a, q| (a.0.min(q.amps), a.1.max(q.amps)));
        assert!(hi - lo < 1e-12, "{lo} {hi}");
    }

    /// One slot for the zero check of another range (blank), one for the 24 V check (input 4): no gap, no value, time kept.
    #[test]
    fn the_units_own_checks_are_not_lost_samples() {
        let run = |mid: &[u8]| {
            let mut fl = vec![3u8, 0, 3, 0];
            fl.extend_from_slice(mid);
            fl.extend([3, 0]);
            let codes = vec![20_000u16; fl.len()];
            let mut d = Decoder::new();
            d.feed(&encode_frame(&Header { seq: 1, ..Default::default() }, &codes, &fl));
            let (mut p, mut out) = (Pairer::default(), Vec::new());
            p.push_frame(&d.next_frame().unwrap(), &mut out);
            p.flush(&mut out);
            assert!(out.iter().enumerate().all(|(k, q)| q.t == k as u64));
            (p.gap_points, out.iter().filter(|q| q.skip).count(), out.len())
        };
        assert_eq!(run(&[3, 0x21, 3, 4, 4, 0]), (0, 3, 6));
        // the sample after the 24 V check is blank too, in a current and in a voltage slot
        assert_eq!(run(&[3, 4, 0x23, 0, 3, 0]), (0, 2, 6));
        assert_eq!(run(&[4, 0x20, 3, 0, 3, 0]), (0, 1, 6));
        // the DAC on the ADC's bus is set: a pause of 4 slots, then 3 samples dropped
        assert_eq!(run(&[3, 0x10]), (0, 3, 6));
        assert_eq!(run(&[0x13, 0x10, 0x13, 0]), (0, 4, 7));
        // 100 us and more without a value is a gap.
        assert_eq!(run(&[3u8, 0x20].repeat(40)), (0, 40, 43));
        assert_eq!(run(&[3u8, 0x20].repeat(41)), (41, 0, 44));
        assert_eq!(run(&[3u8, 0x20].repeat(50)), (50, 0, 53));
    }

    /// A pause has the mean of its neighbours for charge and energy, one neighbour beside lost samples and at the ends.
    #[test]
    fn a_pause_takes_its_neighbours() {
        let frame = |seq, lost_gap, slots: &[(u16, u8)]| {
            let (c, fl): (Vec<u16>, Vec<u8>) = slots.iter().flat_map(|s| [(20_000, 3u8), *s]).unzip();
            encode_frame(&Header { seq, lost_gap, ..Default::default() }, &c, &fl)
        };
        const NONE: (u16, u8) = (9, 0x20);
        let read = |frames: &[Vec<u8>]| {
            let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
            frames.iter().for_each(|b| d.feed(b));
            while let Some(f) = d.next_frame() {
                p.push_frame(&f, &mut out);
            }
            p.flush(&mut out);
            assert!(out.iter().enumerate().all(|(k, q)| q.t == k as u64), "in order, none twice");
            out
        };
        let (a, b) = ((20_000, 0), (30_000, 0));
        let one = |c| read(&[frame(0, 0, &[c])])[0].amps;
        let (x, y) = (one(a), one(b));
        let amps = |o: &[Point]| o.iter().map(|q| (q.skip, q.amps)).collect::<Vec<_>>();
        // across the edge of a frame
        let o = read(&[frame(0, 0, &[a, NONE]), frame(1, 0, &[NONE, b])]);
        assert_eq!(amps(&o), [(false, x), (true, (x + y) / 2.0), (true, (x + y) / 2.0), (false, y)]);
        assert!((o[1].watts - (x + y) / 2.0 * o[0].volts).abs() < 1e-15 && o[1].volts == o[0].volts);
        // at the start and the end
        assert_eq!(amps(&read(&[frame(0, 0, &[NONE, b, NONE])])), [(true, y), (false, y), (true, y)]);
        // beside lost samples: 2 lost points after the pause, or a frame missing with nothing said
        let o = read(&[frame(0, 0, &[a, NONE]), frame(1, 4, &[NONE, b])]);
        assert_eq!(amps(&o)[..2], [(false, x), (true, x)]);
        assert_eq!(amps(&o)[4..], [(true, y), (false, y)]);
        assert!(o[2..4].iter().all(|q| !q.ok && !q.skip && q.cause == Cause::Lost));
        assert_eq!(amps(&read(&[frame(0, 0, &[a, NONE]), frame(2, 0, &[NONE, b])])), [(false, x), (true, x), (true, y), (false, y)]);
        // no neighbour at all: a gap, no value made up
        assert!(read(&[frame(0, 0, &[NONE, NONE])]).iter().all(|q| !q.ok && !q.skip));
    }

    #[test]
    fn pairs_and_keeps_gaps() {
        // V, I, V, pause of 4 slots, I(drop), V, I
        let codes = [10000u16, 20000, 10000, 20000, 10000, 20000];
        let flags = [3u8, 0, 3, 0x10, 3, 0];
        let mut b = encode_frame(&Header { seq: 1, ..Default::default() }, &codes, &flags);
        b.extend(encode_frame(&Header { seq: 2, lost_gap: 4, ..Default::default() }, &codes[..2], &flags[..2]));
        let mut d = Decoder::new();
        d.feed(&b);
        let mut p = Pairer::default();
        let mut out = Vec::new();
        while let Some(f) = d.next_frame() {
            p.push_frame(&f, &mut out);
        }
        p.flush(&mut out);
        let ok: Vec<bool> = out.iter().map(|x| x.ok).collect();
        assert_eq!(ok, vec![true, false, false, false, true, false, false, true]);
        let ts: Vec<u64> = out.iter().map(|x| x.t).collect();
        assert_eq!(ts, vec![0, 1, 2, 3, 4, 5, 6, 7]);
        assert_eq!(p.gap_points, 2);
    }

    /// Data without the capacitor's figures (old firmware, the demo), the range changes all the time: nothing may pile up.
    #[test]
    fn nothing_piles_up_without_a_correction() {
        let n = 1000usize;
        let (mut d, mut p, mut out, mut most) = (Decoder::new(), Pairer::default(), Vec::new(), 0);
        for seq in 0..4000u32 {
            let fl: Vec<u8> = (0..n).map(|k| if k % 2 == 0 { 3 } else { ((k / 50 + seq as usize) % 3) as u8 }).collect();
            d.feed(&encode_frame(&Header { seq, ..Default::default() }, &vec![20_000u16; n], &fl));
            while let Some(f) = d.next_frame() {
                out.clear();
                p.push_frame(&f, &mut out);
            }
            if seq == 1000 {
                most = p.slope.kept() + p.edge.kept();
            }
        }
        assert!(most > 0 && p.slope.kept() + p.edge.kept() <= most + 200, "{most} at first, {} later", p.slope.kept() + p.edge.kept());
    }
}
