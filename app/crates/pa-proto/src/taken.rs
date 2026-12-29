//! What the unit takes off its samples, beside the codes in the frame's header. Layout: firmware src/board/CapList.h.

/// Steps the unit has done, in `Taken::did`.
pub const DID_BEND: u8 = 1;
pub const DID_CAP: u8 = 2;
/// us of a bin.
pub const BIN_US: u32 = 20;
const ENDS: usize = 3;
const HEAD: usize = 16 + 6 * ENDS;
/// A unit of the values, A.
const UNIT: f64 = 8e-9;

#[derive(Clone, Copy, Debug)]
pub struct Taken<'a> {
    pub did: u8,
    /// us from the start of its bin to the first sample.
    pub phase: u32,
    /// To add at the first and the last sample, A.
    pub bend: [f64; 2],
    unit: f64,
    curve: (usize, usize),
    ends: &'a [u8],
    values: &'a [u8],
}

fn i24(b: &[u8]) -> f64 {
    (i32::from_le_bytes([0, b[0], b[1], b[2]]) >> 8) as f64
}

impl<'a> Taken<'a> {
    /// None: the unit says nothing, or the list is damaged.
    pub fn read(b: &'a [u8]) -> Option<Taken<'a>> {
        let n = *b.get(2)? as usize;
        if b[0] == 0 || b.len() < HEAD + 3 * n || b[3] > 24 || b[6] as usize > ENDS {
            return None;
        }
        let bend = |o: usize| i32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]]) as f64 * 1e-9;
        Some(Taken {
            did: b[0],
            phase: b[1] as u32,
            bend: [bend(8), bend(12)],
            unit: UNIT * (1u32 << b[3]) as f64,
            curve: (b[4] as usize, b[5] as usize),
            ends: &b[16..16 + 6 * b[6] as usize],
            values: &b[HEAD..HEAD + 3 * n],
        })
    }

    pub fn is_empty(&self) -> bool {
        self.values.is_empty()
    }

    fn bin_value(&self, bin: usize) -> f64 {
        self.values.get(3 * bin..3 * bin + 3).map_or(0.0, i24) * self.unit
    }

    /// To take off at `us` behind the start of the first sample's bin, A. A bin can have a value of its own for its first us.
    pub fn at(&self, us: f64) -> f64 {
        let x = us / BIN_US as f64;
        let bin = x as usize;
        if let Some(e) = self.ends.chunks_exact(6).find(|e| e[0] as usize == bin && us - (bin as u32 * BIN_US) as f64 <= e[1] as f64) {
            return i24(&e[2..5]) * self.unit;
        }
        let (a, b) = self.curve;
        if bin < a || bin > b || a == b {
            return self.bin_value(bin);
        }
        // The line between the middles of two bins, the last ones on beyond the ends of the curve.
        let k = ((x - 0.5).max(0.0) as usize).clamp(a, b - 1);
        let (p, q) = (self.bin_value(k), self.bin_value(k + 1));
        p + (q - p) * (x - 0.5 - k as f64)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_what_the_unit_writes() {
        let mut b = vec![3u8, 7, 4, 1, 1, 3, 1, 0];
        b.extend(1000i32.to_le_bytes());
        b.extend((-500i32).to_le_bytes());
        b.extend([1, 5, 0xFF, 0xFF, 0xFF, 0]);
        b.extend([0; 12]);
        for v in [5i32, 10, 20, -40] {
            b.extend(&v.to_le_bytes()[..3]);
        }
        b.extend([0; 2]);
        let t = Taken::read(&b).unwrap();
        assert_eq!((t.did, t.phase), (3, 7));
        assert!((t.bend[0] - 1e-6).abs() < 1e-15 && (t.bend[1] + 0.5e-6).abs() < 1e-15);
        let at = |us: f64| (t.at(us) * 1e9).round();
        assert_eq!([at(3.0), at(19.9), at(24.0), at(30.0), at(50.0), at(40.0), at(60.0), at(80.0)], [80.0, 80.0, -16.0, 160.0, 320.0, 240.0, -160.0, 0.0]);
        assert!(Taken::read(&b[..40]).is_none() && Taken::read(&[]).is_none());
    }
}
