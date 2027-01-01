//! pa-proto: the PowerAnalyzer sample stream (PAS1 frames), the same over USB 3.0 and Ethernet port 5026.
//!
//! Layout source: `firmware/main-h417/src/board/Usb.h` (`Usb::Hdr`, 64 B) and `firmware/main-h417/tools/pa_stream.py`.
//! Counters match `pa_stream.py` one for one, so a PC capture and a Python capture report the same losses.
//! std only, no allocation per sample. Builds for native and wasm32.

#![forbid(unsafe_code)]

/// "PAS1" little endian.
pub mod unpack;

pub const MAGIC: u32 = 0x3153_4150;
pub const HDR_BYTES: usize = 64;
/// More frames than this missing in a row: another stream, not a hole in this one.
const GONE_MAX: u32 = 1 << 20;
/// Frames larger than this are treated as a broken header (same limit as the firmware tools).
pub const MAX_FRAME_BYTES: usize = 1 << 16;

/// Header flag bits (`Usb::kRangeMask`, `kOn`, `kPrevBad`).
pub const F_RANGE_MASK: u16 = 0x3;
pub const F_ON: u16 = 0x10;
pub const F_PREV_BAD: u16 = 0x20;
/// The unit's zero sweep behind the open relay: the voltage codes are OUT+, the posts have 0 V (firmware m34 on).
pub const F_AWAY: u16 = 0x04;
/// The current of the capacitor on OUT+ is still in the samples: C dV/dt, C in turn 7 of `g24`.
pub const F_SLOPE: u16 = 0x08;
/// The correction fields are valid (docs/CORRECTION-FIRMWARE-SPEC.md).
pub const F_CORR: u16 = 0x40;
/// The setpoint moved in this frame.
pub const F_MOVE: u16 = 0x80;
/// In `Header::lag`: the user fixed the range. A change of amplifier moves no shunt, so OUT+ gets no recharge (m56 on).
pub const LAG_FIXED: u8 = 0x80;
/// In `lag`: a start of the output, the unit's own capacitor charges to the set voltage.
pub const LAG_START: u8 = 0x40;
/// In `lag`, with it: the relay has no contact yet. What is measured is the unit's own capacitor alone.
pub const LAG_OPEN: u8 = 0x20;

/// The high byte of the header flags: lines the logic bytes hold, bit 8 is D0. 0 without a logic block.
pub const LOGIC_SHIFT: u32 = 8;

/// Per-sample flag byte: channel in bits 2:0, state in bits 5:4.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Channel {
    Low,
    Mid,
    High,
    Volt,
    Other(u8),
}

impl Channel {
    #[inline]
    pub fn from_flag(f: u8) -> Self {
        match f & 7 {
            0 => Channel::Low,
            1 => Channel::Mid,
            2 => Channel::High,
            3 => Channel::Volt,
            n => Channel::Other(n),
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SampleState {
    Valid,
    Drop,
    Blank,
    Unknown,
}

impl SampleState {
    #[inline]
    pub fn from_flag(f: u8) -> Self {
        match (f >> 4) & 3 {
            0 => SampleState::Valid,
            1 => SampleState::Drop,
            2 => SampleState::Blank,
            _ => SampleState::Unknown,
        }
    }
}

/// Bytes 64 to 87 of a longer header: what MID and HIGH add on top of `corr_na` at the lowest and highest OUT+ of the frame.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Ends {
    pub lo_uv: i32,
    pub hi_uv: i32,
    pub mid_na: [i32; 2],
    pub high_na: [i32; 2],
}
pub const HDR_ENDS: usize = 88;
/// With `move_at` behind the ends (firmware m180 on).
pub const HDR_MOVE: usize = 92;

/// `Usb::Hdr`, decoded.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Header {
    pub magic: u32,
    pub proto: u16,
    pub hdr_bytes: u16,
    pub frame_bytes: u32,
    pub seq: u32,
    pub run: u32,
    pub first: u32,
    pub count: u16,
    pub flags: u16,
    pub lost_gap: u32,
    pub lost_total: u32,
    pub acq_drops: u32,
    pub sps: u32,
    pub t_us: u32,
    pub lag: u8,
    /// Takes turns by `seq`: microvolts to add, gains, range offsets, HIGH's knee. Signed, 24 bits.
    pub g24: i32,
    pub codes_off: u32,
    pub flags_off: u32,
    /// Nanoamps to add after the gain, in every range. `i32::MIN`: no current value.
    pub corr_na: i32,
    /// Firmware from 12-22 evening on, with `F_CORR`.
    pub ends: Option<Ends>,
    /// Sample of this frame, from 1, where the set voltage starts to move, with `MOVE_OFF` for a switch-off. 0: nowhere.
    pub move_at: u16,
    /// The relays, `RLY_*`. 0: an older firmware.
    pub relays: u16,
}
pub const MOVE_OFF: u16 = 0x8000;
/// In `relays`: the unit tells them; the state at the end of the frame; a change in it, at the sample in bits 10:0.
pub const RLY_KNOWN: u16 = 0x2000;
pub const RLY_OUT: u16 = 0x4000;
pub const RLY_DIS: u16 = 0x8000;
pub const RLY_CHANGE: u16 = 0x0800;
/// Beside them: a rise out of LOW starts with the change into MID (firmware m186 on).
pub const RISE_TIMED: u16 = 0x1000;

#[inline]
fn u16le(b: &[u8], o: usize) -> u16 {
    u16::from_le_bytes([b[o], b[o + 1]])
}
#[inline]
fn u32le(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]])
}

impl Header {
    /// Parse 64 bytes. Does not check the magic: the decoder does.
    pub fn parse(b: &[u8]) -> Option<Header> {
        if b.len() < HDR_BYTES {
            return None;
        }
        let i = |o: usize| u32le(b, o) as i32;
        let ends = (u16le(b, 6) as usize >= HDR_ENDS && b.len() >= HDR_ENDS && u16le(b, 26) & F_CORR != 0)
            .then(|| Ends { lo_uv: i(64), hi_uv: i(68), mid_na: [i(72), i(76)], high_na: [i(80), i(84)] });
        Some(Header {
            ends,
            move_at: if u16le(b, 6) as usize >= HDR_MOVE && b.len() >= HDR_MOVE { u16le(b, 88) } else { 0 },
            relays: if u16le(b, 6) as usize >= HDR_MOVE && b.len() >= HDR_MOVE { u16le(b, 90) } else { 0 },
            magic: u32le(b, 0),
            proto: u16le(b, 4),
            hdr_bytes: u16le(b, 6),
            frame_bytes: u32le(b, 8),
            seq: u32le(b, 12),
            run: u32le(b, 16),
            first: u32le(b, 20),
            count: u16le(b, 24),
            flags: u16le(b, 26),
            lost_gap: u32le(b, 28),
            lost_total: u32le(b, 32),
            acq_drops: u32le(b, 36),
            sps: u32le(b, 40),
            t_us: u32le(b, 44),
            lag: b[48],
            g24: i32::from_le_bytes([0, b[49], b[50], b[51]]) >> 8,
            codes_off: u32le(b, 52),
            flags_off: u32le(b, 56),
            corr_na: u32le(b, 60) as i32,
        })
    }

    #[inline]
    pub fn range(&self) -> Channel {
        Channel::from_flag((self.flags & F_RANGE_MASK) as u8)
    }
    #[inline]
    pub fn output_on(&self) -> bool {
        self.flags & F_ON != 0
    }
    #[inline]
    pub fn logic_mask(&self) -> u8 {
        (self.flags >> LOGIC_SHIFT) as u8
    }
    #[inline]
    pub fn prev_bad(&self) -> bool {
        self.flags & F_PREV_BAD != 0
    }
}

/// One decoded data frame: header plus borrowed codes and flags.
pub struct Frame<'a> {
    pub hdr: Header,
    /// Little-endian u16 codes, `hdr.count` of them.
    pub codes: &'a [u8],
    /// One flag byte per sample.
    pub flags: &'a [u8],
    /// One byte per current and voltage pair (`hdr.count / 2`), D0 is bit 0. Empty without a logic block.
    pub logic: &'a [u8],
}

impl<'a> Frame<'a> {
    #[inline]
    pub fn code(&self, k: usize) -> u16 {
        u16le(self.codes, 2 * k)
    }
}

/// Loss and quality counters. Never reset by the decoder; shown with every recording.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Counters {
    pub frames: u64,
    pub idle: u64,
    /// Frames whose samples were confirmed good by the next frame (no kPrevBad).
    pub good: u64,
    /// Frames the next frame flagged bad.
    pub bad: u64,
    /// Samples the unit could not send (sum of lostGap).
    pub lost: u64,
    pub resync: u64,
    pub seq_gap: u64,
    pub valid: u64,
    pub drop: u64,
    pub blank: u64,
}

#[derive(Debug, PartialEq, Eq)]
pub enum FrameError {
    BadMagic,
    BadLength,
    BadOffsets,
}

/// Byte-stream decoder: feed any chunk, take whole frames out. Mirrors `pa_stream.Stream`.
#[derive(Default)]
pub struct Decoder {
    buf: Vec<u8>,
    start: usize,
    last_seq: Option<u32>,
    last_run: Option<u32>,
    pending: u64,
    pub counters: Counters,
    pub last: Option<Header>,
}

impl Decoder {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn feed(&mut self, data: &[u8]) {
        if self.start > 0 && self.start >= self.buf.len() / 2 {
            self.buf.drain(..self.start);
            self.start = 0;
        }
        self.buf.extend_from_slice(data);
    }

    /// Bytes fed and not taken as frames yet.
    pub fn waiting(&self) -> usize {
        self.buf.len() - self.start
    }

    /// Next whole frame, or None until more bytes arrive. Idle frames are counted and returned too (count 0).
    pub fn next_frame(&mut self) -> Option<Frame<'_>> {
        loop {
            let b = &self.buf[self.start..];
            if b.len() < HDR_BYTES {
                return None;
            }
            if u32le(b, 0) != MAGIC {
                self.counters.resync += 1;
                let skip = find_magic(&b[1..]).map(|k| k + 1).unwrap_or(b.len() - 3);
                self.start += skip;
                continue;
            }
            let mut h = Header::parse(b)?;
            let fb = h.frame_bytes as usize;
            if !(HDR_BYTES..=MAX_FRAME_BYTES).contains(&fb) {
                self.counters.resync += 1;
                self.start += 4;
                continue;
            }
            if b.len() < fb {
                return None;
            }
            let n = h.count as usize;
            let (co, fo) = (h.codes_off as usize, h.flags_off as usize);
            // The logic block follows the flags. A frame too short for it has a damaged header.
            let ln = if h.logic_mask() != 0 { n / 2 } else { 0 };
            if n > 0 && (co.saturating_add(2 * n) > fb || fo.saturating_add(n + ln) > fb) {
                self.counters.resync += 1;
                self.start += 4;
                continue;
            }
            // Counters, in pa_stream.py order.
            let c = &mut self.counters;
            if let Some(s) = self.last_seq {
                if h.seq != s.wrapping_add(1) {
                    c.seq_gap += 1;
                    // The unit numbers every frame it sends and says itself what it left out. Frames gone without a word were
                    // lost on the way or in a damaged file: their samples are missing, each frame as long as this one.
                    let gone = h.seq.wrapping_sub(s).wrapping_sub(1);
                    if h.lost_gap == 0 && gone < GONE_MAX && self.last_run == Some(h.run) {
                        h.lost_gap = if n > 0 { gone.saturating_mul(n as u32) } else { self.last.map_or(0, |l| gone_before_idle(gone, &l, &h)) };
                    }
                }
            }
            self.last_seq = Some(h.seq);
            self.last_run = Some(h.run);
            if h.prev_bad() {
                c.bad += 1;
            } else {
                c.good += self.pending;
            }
            self.pending = 0;
            c.lost += h.lost_gap as u64;
            c.frames += 1;
            if n > 0 {
                for &f in &b[fo..fo + n] {
                    match SampleState::from_flag(f) {
                        SampleState::Valid => c.valid += 1,
                        SampleState::Drop => c.drop += 1,
                        SampleState::Blank => c.blank += 1,
                        SampleState::Unknown => {}
                    }
                }
                self.pending = n as u64;
            } else {
                c.idle += 1;
            }
            self.last = Some(h);
            let s = self.start;
            self.start += fb;
            let fr = &self.buf[s..s + fb];
            let (codes, flags) = if n > 0 { (&fr[co..co + 2 * n], &fr[fo..fo + n]) } else { (&fr[0..0], &fr[0..0]) };
            let logic = if n > 0 { &fr[fo + n..fo + n + ln] } else { &fr[0..0] };
            return Some(Frame { hdr: h, codes, flags, logic });
        }
    }
}

/// Time between two frames without samples, us (firmware CFG_USB_IDLE_MS).
const IDLE_US: f64 = 100_000.0;
/// Samples in the `gone` frames between one with samples and one without: the sampling stopped somewhere among them. The clock of the
/// unit tells how many were without samples too. The same rule in ui/src/state/cropmath.ts and python decode.py.
fn gone_before_idle(gone: u32, last: &Header, h: &Header) -> u32 {
    let (n, us) = (last.count as u32, h.t_us.wrapping_sub(last.t_us) as f64);
    if n == 0 {
        return 0; // idle before too
    }
    let each = n as f64 * 1e6 / if last.sps == 0 { 800_000.0 } else { last.sps as f64 };
    let idle = ((us - gone as f64 * each) / (IDLE_US - each)).round().clamp(0.0, gone as f64) as u32;
    (gone - idle).saturating_mul(n)
}

fn find_magic(b: &[u8]) -> Option<usize> {
    b.windows(4).position(|w| w == b"PAS1")
}

/// Build a frame in the firmware's layout. For tests, the simulator and the web demo.
pub fn encode_frame(h: &Header, codes: &[u16], flags: &[u8]) -> Vec<u8> {
    assert_eq!(codes.len(), flags.len());
    let n = codes.len();
    let co = match h.ends {
        Some(_) if h.move_at != 0 || h.relays != 0 => HDR_MOVE,
        Some(_) => HDR_ENDS,
        None => HDR_BYTES,
    };
    let fo = co + 2 * n;
    let fb = fo + n;
    let mut v = vec![0u8; fb];
    v[0..4].copy_from_slice(&MAGIC.to_le_bytes());
    v[4..6].copy_from_slice(&h.proto.to_le_bytes());
    v[6..8].copy_from_slice(&(co as u16).to_le_bytes());
    v[8..12].copy_from_slice(&(fb as u32).to_le_bytes());
    v[12..16].copy_from_slice(&h.seq.to_le_bytes());
    v[16..20].copy_from_slice(&h.run.to_le_bytes());
    v[20..24].copy_from_slice(&h.first.to_le_bytes());
    v[24..26].copy_from_slice(&(n as u16).to_le_bytes());
    v[26..28].copy_from_slice(&h.flags.to_le_bytes());
    v[28..32].copy_from_slice(&h.lost_gap.to_le_bytes());
    v[32..36].copy_from_slice(&h.lost_total.to_le_bytes());
    v[36..40].copy_from_slice(&h.acq_drops.to_le_bytes());
    v[40..44].copy_from_slice(&h.sps.to_le_bytes());
    v[44..48].copy_from_slice(&h.t_us.to_le_bytes());
    v[48] = h.lag;
    v[49..52].copy_from_slice(&h.g24.to_le_bytes()[..3]);
    v[52..56].copy_from_slice(&(co as u32).to_le_bytes());
    v[56..60].copy_from_slice(&(fo as u32).to_le_bytes());
    v[60..64].copy_from_slice(&h.corr_na.to_le_bytes());
    if let Some(e) = h.ends {
        for (k, x) in [e.lo_uv, e.hi_uv, e.mid_na[0], e.mid_na[1], e.high_na[0], e.high_na[1]].iter().enumerate() {
            v[64 + 4 * k..68 + 4 * k].copy_from_slice(&x.to_le_bytes());
        }
        if co == HDR_MOVE {
            v[88..90].copy_from_slice(&h.move_at.to_le_bytes());
            v[90..92].copy_from_slice(&h.relays.to_le_bytes());
        }
    }
    for (k, c) in codes.iter().enumerate() {
        v[co + 2 * k..co + 2 * k + 2].copy_from_slice(&c.to_le_bytes());
    }
    v[fo..fb].copy_from_slice(flags);
    v
}

/// `encode_frame` with a logic block: one byte per pair after the flags, `mask` says which lines are real.
pub fn encode_frame_logic(h: &Header, codes: &[u16], flags: &[u8], mask: u8, logic: &[u8]) -> Vec<u8> {
    assert_eq!(logic.len(), codes.len() / 2);
    let mut v = encode_frame(h, codes, flags);
    v.extend_from_slice(logic);
    let fb = v.len() as u32;
    v[8..12].copy_from_slice(&fb.to_le_bytes());
    v[27] = mask;
    v
}

#[cfg(test)]
mod tests {
    use super::*;

    fn frame(seq: u32, n: usize, flags: u16, gap: u32) -> Vec<u8> {
        let h = Header { seq, flags, lost_gap: gap, sps: 800_000, ..Default::default() };
        let codes: Vec<u16> = (0..n as u16).collect();
        let fl: Vec<u8> = (0..n).map(|k| if k % 2 == 0 { 0 } else { 3 }).collect();
        encode_frame(&h, &codes, &fl)
    }

    #[test]
    fn header_is_64_bytes_and_round_trips() {
        let b = frame(7, 4, F_ON | 1, 0);
        let h = Header::parse(&b).unwrap();
        assert_eq!(h.magic, MAGIC);
        assert_eq!(h.seq, 7);
        assert_eq!(h.count, 4);
        assert!(h.output_on());
        assert_eq!(h.range(), Channel::Mid);
        assert_eq!(h.frame_bytes as usize, 64 + 4 * 3);
    }

    #[test]
    fn correction_fields_round_trip_with_sign() {
        for (g, c) in [(0, 0), (-1, -70_250), (-(1 << 23), i32::MIN), ((1 << 23) - 1, i32::MAX)] {
            let h = Header { flags: F_CORR, g24: g, corr_na: c, lag: 9, ..Default::default() };
            let p = Header::parse(&encode_frame(&h, &[1], &[0])).unwrap();
            assert_eq!((p.g24, p.corr_na, p.lag, p.codes_off), (g, c, 9, 64));
        }
    }

    #[test]
    fn decodes_split_chunks_and_counts() {
        let mut all = Vec::new();
        all.extend(frame(1, 8, 0, 0));
        all.extend(frame(2, 0, 0, 0)); // idle
        all.extend(frame(4, 8, F_PREV_BAD, 5)); // seq gap, previous bad, 5 lost
        let mut d = Decoder::new();
        let mut got = 0;
        for chunk in all.chunks(7) {
            d.feed(chunk);
            while let Some(f) = d.next_frame() {
                if f.hdr.count > 0 {
                    assert_eq!(f.code(3), 3);
                }
                got += 1;
            }
        }
        assert_eq!(got, 3);
        let c = d.counters;
        assert_eq!((c.frames, c.idle, c.seq_gap, c.lost, c.bad), (3, 1, 1, 5, 1));
        assert_eq!(c.valid, 16);
    }

    #[test]
    fn frames_gone_without_a_word_are_lost_samples() {
        let run = |seq, run, gap| encode_frame(&Header { seq, run, lost_gap: gap, sps: 800_000, ..Default::default() }, &[5u16; 8], &[0u8; 8]);
        let lost = |fr: &[Vec<u8>]| {
            let mut d = Decoder::new();
            fr.iter().for_each(|f| d.feed(f));
            let mut last = 0;
            while let Some(f) = d.next_frame() {
                last = f.hdr.lost_gap;
            }
            (d.counters.lost, last)
        };
        assert_eq!(lost(&[run(1, 1, 0), run(5, 1, 0)]), (24, 24)); // 3 frames of 8
        assert_eq!(lost(&[run(1, 1, 0), run(5, 1, 6)]), (6, 6)); // the unit said it
        assert_eq!(lost(&[run(1, 1, 0), run(5, 2, 0)]), (0, 0)); // it started again
        assert_eq!(lost(&[run(5, 1, 0), run(1, 1, 0)]), (0, 0)); // back: another stream
    }

    #[test]
    fn frames_gone_before_an_idle_one_are_lost_samples_too() {
        // 8 samples at 800 kSPS are 10 us. Idle frames come every 100 ms.
        let fr = |seq, n: usize, t_us| encode_frame(&Header { seq, run: 1, t_us, sps: 800_000, ..Default::default() }, &vec![5u16; n], &vec![0u8; n]);
        let lost = |fr: &[Vec<u8>]| {
            let mut d = Decoder::new();
            fr.iter().for_each(|f| d.feed(f));
            let mut last = 0;
            while let Some(f) = d.next_frame() {
                last = f.hdr.lost_gap;
            }
            (d.counters.lost, last)
        };
        assert_eq!(lost(&[fr(1, 8, 100), fr(5, 0, 140)]), (24, 24), "3 frames of 8");
        assert_eq!(lost(&[fr(1, 8, 100), fr(5, 0, 200_130)]), (8, 8), "one with samples, then two idle ones");
        assert_eq!(lost(&[fr(1, 8, 100), fr(2, 0, 110), fr(5, 0, 300_110)]), (0, 0), "idle ones only");
        assert_eq!(lost(&[fr(1, 8, u32::MAX - 19), fr(5, 0, 20)]), (24, 24), "the clock wraps");
    }

    #[test]
    fn resyncs_after_garbage() {
        let mut d = Decoder::new();
        d.feed(b"xxxxxxxxxxx");
        d.feed(&frame(1, 2, 0, 0));
        assert!(d.next_frame().is_some());
        assert!(d.counters.resync >= 1);
    }

    fn with_logic(seq: u32, n: usize) -> Vec<u8> {
        let codes: Vec<u16> = (0..n as u16).collect();
        let fl: Vec<u8> = (0..n).map(|k| if k % 2 == 0 { 3 } else { 0 }).collect();
        let lg: Vec<u8> = (0..n / 2).map(|k| (k as u8).wrapping_mul(37)).collect();
        encode_frame_logic(&Header { seq, ..Default::default() }, &codes, &fl, 0x0F, &lg)
    }

    #[test]
    fn a_frame_without_logic_is_the_same_bytes_as_before() {
        // Written out by hand from Usb.h as it was before the logic block: byte 27 is 0.
        let b = frame(7, 2, F_ON | 1, 0);
        let mut want = vec![0u8; 70];
        want[0..4].copy_from_slice(b"PAS1");
        want[6] = 64;
        want[8] = 70;
        want[12] = 7;
        want[24] = 2;
        want[26] = 0x11;
        want[40..44].copy_from_slice(&800_000u32.to_le_bytes());
        want[52] = 64;
        want[56] = 68;
        want[66] = 1;
        want[69] = 3;
        assert_eq!(b, want);
        let mut d = Decoder::new();
        d.feed(&b);
        let f = d.next_frame().unwrap();
        assert_eq!((f.logic.len(), f.hdr.logic_mask()), (0, 0));
    }

    #[test]
    fn logic_block_is_read_and_mixes_with_plain_frames() {
        let mut all = with_logic(1, 10);
        assert_eq!(all.len(), 64 + 30 + 5);
        all.extend(frame(2, 10, 0, 0));
        all.extend(with_logic(3, 10));
        let mut d = Decoder::new();
        let mut got: Vec<(u8, Vec<u8>, u16)> = Vec::new();
        for chunk in all.chunks(11) {
            d.feed(chunk);
            while let Some(f) = d.next_frame() {
                got.push((f.hdr.logic_mask(), f.logic.to_vec(), f.code(9)));
            }
        }
        let l = vec![0u8, 37, 74, 111, 148];
        assert_eq!(got, vec![(15, l.clone(), 9), (0, vec![], 9), (15, l, 9)]);
        assert_eq!((d.counters.resync, d.counters.seq_gap, d.counters.valid), (0, 0, 30));
    }

    #[test]
    fn a_damaged_place_of_the_logic_block_drops_the_frame_and_counts_it() {
        // The block starts behind the flags: a wrong offset of the flags moves it past the end, near the top of u32
        // too. A wrong frame length cuts it. The 64 + 30 + 5 bytes of the frame: flags at 84, logic at 94 to 98.
        for (at, v) in [(56, 85u32), (56, 94), (56, u32::MAX), (56, u32::MAX - 12), (8, 98), (8, 94)] {
            let mut b = with_logic(1, 10);
            b[at..at + 4].copy_from_slice(&v.to_le_bytes());
            b.extend(with_logic(2, 10));
            let mut d = Decoder::new();
            d.feed(&b);
            let f = d.next_frame().unwrap();
            assert_eq!((f.hdr.seq, f.logic.len()), (2, 5), "byte {at} = {v}");
            assert!(d.next_frame().is_none());
            assert!(d.counters.resync >= 1);
            assert_eq!(d.counters.frames, 1);
        }
    }

    #[test]
    fn a_mask_without_a_block_is_damage() {
        let mut b = frame(1, 10, 0, 0);
        b[27] = 0x30;
        b.extend(frame(2, 10, 0, 0));
        let mut d = Decoder::new();
        d.feed(&b);
        assert_eq!(d.next_frame().unwrap().hdr.seq, 2);
        assert!(d.counters.resync >= 1);
    }
}
