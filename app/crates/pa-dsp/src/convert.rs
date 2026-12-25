//! Code to amps and volts.
//!
//! The default `Cal` is the nominal chain from `tools/raw/rawdec.rs` with NO board correction. The unit sends its own
//! correction in the frame header (docs/CORRECTION-FIRMWARE-SPEC.md): `absorb` takes it in. Until all of it is
//! known the values are labelled uncorrected in the UI.

use pa_proto::{Channel, Ends, Header, F_CORR, F_SLOPE};

/// Frames without a correction before the unit counts as sending none: 0.5 s.
const BARE_MAX: u32 = 200;
/// In turn 3: turn 4 is the user's reference.
const REF_MARK: i32 = 0x7F_FFFF;

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Cal {
    /// ADC reference, microvolts.
    pub vref_uv: f64,
    /// INA output at zero current, microvolts.
    pub ina_ref_uv: f64,
    /// Volts per amp per range: LOW 4000, MID 40, HIGH 0.4.
    pub gain_v_per_a: [f64; 3],
    /// Added in every range, amps: LOW's offset less its zero and the capacitor.
    pub base_a: f64,
    /// Added on top of it per range, amps.
    pub over_low_a: [f64; 3],
    /// The same for MID and HIGH at the two ends of the frame's OUT+, used in place of `over_low_a` when sent.
    pub ends: Option<Ends>,
    /// The capacitor on OUT+, farads. `slope`: C dV/dt is in this frame's current.
    pub cap_f: f64,
    pub slope: bool,
    /// HIGH: added in full from `knee_at_a` up, in proportion below.
    pub knee_a: f64,
    pub knee_at_a: f64,
    /// The user's zero with the output on, amps: `base_a` has it taken off already, HIGH's knee goes by the true current.
    /// Turn 4 as sent, and whether turn 3 marked it as this. Older firmware sent the offsets of MID and HIGH there.
    turn4: f64,
    marked: bool,
    /// The unit has no current value for this frame: the output was moving.
    pub no_current: bool,
    /// Voltage divider ratio on the voltage channel.
    pub v_div: f64,
    /// Gain correction per range: 1 is none.
    pub gain_fix: [f64; 3],
    /// Volts to add.
    pub offset_v: f64,
    /// Turns of the header's correction seen so far, one bit each.
    seen: u16,
    /// Frames in a row without a correction after ones that had it, and the run they belong to.
    bare: u32,
    run: u32,
    /// False until the unit's whole correction is known.
    pub corrected: bool,
}

impl Default for Cal {
    fn default() -> Self {
        Cal {
            vref_uv: 2_500_000.0,
            ina_ref_uv: 50_080.0,
            gain_v_per_a: [4000.0, 40.0, 0.4],
            base_a: 0.0,
            over_low_a: [0.0; 3],
            ends: None,
            cap_f: 0.0,
            slope: false,
            knee_a: 0.0,
            knee_at_a: 0.0,
            turn4: 0.0,
            marked: false,
            no_current: false,
            v_div: 0.153976,
            gain_fix: [1.0; 3],
            offset_v: 0.0,
            seen: 0,
            bare: 0,
            run: 0,
            corrected: false,
        }
    }
}

#[derive(Clone, Copy, Debug, Default)]
pub struct Converter {
    pub cal: Cal,
}

impl Converter {
    pub fn new(cal: Cal) -> Self {
        Converter { cal }
    }

    /// Take in the correction a frame header carries. Frames that
    /// miss it for a moment have no current value: a nominal one would look like a spike. After 0.5 s, or in a new run, the
    /// unit sends none: nominal, and labelled so.
    pub fn absorb(&mut self, h: &Header) {
        if h.count == 0 {
            return;
        }
        let c = &mut self.cal;
        if h.flags & F_CORR == 0 {
            if c.seen != 0 {
                c.bare += 1;
                if h.run == c.run && c.bare <= BARE_MAX {
                    c.no_current = true;
                } else {
                    *c = Cal::default();
                }
            }
            return;
        }
        c.bare = 0;
        c.run = h.run;
        c.no_current = h.corr_na == i32::MIN;
        c.ends = h.ends;
        c.slope = h.flags & F_SLOPE != 0;
        if !c.no_current {
            c.base_a = h.corr_na as f64 * 1e-9;
        }
        let g = h.g24 as f64;
        let bit = if h.seq & 1 == 1 {
            c.offset_v = g * 1e-6;
            8
        } else {
            let turn = (h.seq >> 1) & 7;
            match turn {
                r @ 0..=2 => c.gain_fix[r as usize] = 1.0 + g / (1u32 << 24) as f64,
                3 => {
                    c.marked = h.g24 == REF_MARK;
                    c.over_low_a[1] = g * 1e-9;
                }
                4 => {
                    c.turn4 = g * 1e-6;
                    c.over_low_a[2] = c.turn4;
                }
                5 => c.knee_a = g * 1e-6,
                6 => c.knee_at_a = g * 1e-6,
                _ => c.cap_f = g * 1e-9,
            }
            turn
        };
        c.seen |= 1 << bit;
        // With C dV/dt in the current, C belongs to it too.
        let all = if c.slope { 0x1FF } else { 0x17F };
        c.corrected = c.seen & all == all;
    }

    #[inline]
    fn code_uv(&self, code: u16) -> f64 {
        code as f64 * self.cal.vref_uv / 65536.0
    }

    /// What range `r` adds over LOW at `volts`. HIGH's zero moves up to 2 mA per volt, so a moving output needs its own value.
    #[inline]
    fn over(&self, r: usize, volts: f64) -> f64 {
        let (Some(e), 1..=2) = (self.cal.ends, r) else { return if self.cal.marked { 0.0 } else { self.cal.over_low_a[r] } };
        let y = if r == 1 { e.mid_na } else { e.high_na };
        let w = (e.hi_uv - e.lo_uv) as f64;
        let k = if w > 0.0 { ((volts * 1e6 - e.lo_uv as f64) / w).clamp(-0.5, 1.5) } else { 0.0 };
        (y[0] as f64 + (y[1] - y[0]) as f64 * k) * 1e-9
    }

    /// Current in amps for a current-channel code at OUT+ `volts`, None for the voltage channel. C dV/dt is still in it.
    #[inline]
    pub fn amps(&self, ch: Channel, code: u16, volts: f64) -> Option<f64> {
        let r = match ch {
            Channel::Low => 0,
            Channel::Mid => 1,
            Channel::High => 2,
            _ => return None,
        };
        let d_v = (self.code_uv(code) - self.cal.ina_ref_uv) * 1e-6;
        let c = &self.cal;
        let a = d_v / c.gain_v_per_a[r] * c.gain_fix[r] + c.base_a + self.over(r, volts);
        if r == 2 && c.knee_at_a > 0.0 {
            let truth = a + if c.marked { c.turn4 } else { 0.0 };
            return Some(a + c.knee_a * (truth / c.knee_at_a).clamp(0.0, 1.0));
        }
        Some(a)
    }

    /// Output voltage in volts for a voltage-channel code.
    #[inline]
    pub fn volts(&self, code: u16) -> f64 {
        self.code_uv(code) * 1e-6 / self.cal.v_div + self.cal.offset_v
    }

    /// A current code at the end of its range (the firmware treats 65535 as a range trip).
    #[inline]
    pub fn is_over(code: u16) -> bool {
        code == u16::MAX
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The load reads 0 under its own reference, and far below 0 when it goes. Whichever turn comes first.
    #[test]
    fn a_reference_keeps_the_knee_of_the_true_current() {
        let (knee, at, r) = (2_592, 250_000, 200_000);
        let read = |mark: i32, from: u32, base: i32, code: u16| {
            let mut c = Converter::default();
            for seq in from..from + 32 {
                let g24 = if seq & 1 == 1 { 0 } else { [0, 0, 0, mark, r, knee, at, 0][(seq >> 1 & 7) as usize] };
                let ends = Some(Ends { lo_uv: 5_000_000, hi_uv: 5_000_000, mid_na: [0; 2], high_na: [0; 2] });
                c.absorb(&Header { seq, count: 2048, flags: F_CORR, g24, corr_na: base, ends, ..Default::default() });
            }
            assert!(c.cal.corrected);
            c.amps(Channel::High, code, 5.0).unwrap()
        };
        for from in 0..16 {
            // Without a reference the ends count, not turns 3 and 4.
            for code in [3400u16, 1313, 30_000] {
                let plain = read(0, from, 0, code);
                let shown = read(REF_MARK, from, -200_000_000, code);
                assert!((plain - shown - 0.2).abs() < 1e-9, "{from} {code}: {plain} {shown}");
            }
        }
    }

    #[test]
    fn matches_rawdec_nominal_chain() {
        let c = Converter::default();
        // rawdec: LOW nA = (uV - 50080) / 4 before its ppm/offset tweaks.
        let code = 20_000u16;
        let uv = code as f64 * 2_500_000.0 / 65536.0;
        let na = (uv - 50_080.0) / 4.0;
        let a = c.amps(Channel::Low, code, 5.0).unwrap();
        assert!((a * 1e9 - na).abs() < 1e-6);
        let mid = c.amps(Channel::Mid, code, 5.0).unwrap() * 1e9;
        assert!((mid - (uv - 50_080.0) * 25.0).abs() < 1e-3);
        assert!(c.amps(Channel::Volt, code, 5.0).is_none());
        let v = c.volts(code);
        assert!((v - uv / 0.153976 * 1e-6).abs() < 1e-12);
    }
}
