//! What the unit takes off its samples, beside the codes in the frame's header. Layout: firmware src/board/CapList.h.

/// Steps the unit has done, in `Taken::did`.
pub const DID_BEND: u8 = 1;
pub const DID_CAP: u8 = 2;
const HEAD: usize = 24;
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
    /// us of a bin.
    bin: f64,
    /// A switch-off: the last bin with a value, and how many of its us have it.
    end: (usize, f64),
    joined: &'a [u8],
    values: &'a [u8],
}

fn i24(b: &[u8]) -> f64 {
    (i32::from_le_bytes([0, b[0], b[1], b[2]]) >> 8) as f64
}

impl<'a> Taken<'a> {
    /// None: the unit says nothing, or the list is damaged.
    pub fn read(b: &'a [u8]) -> Option<Taken<'a>> {
        let n = *b.get(2)? as usize;
        if b[0] == 0 || b.len() < HEAD + 3 * n || b[3] > 24 || b[4] == 0 {
            return None;
        }
        let bend = |o: usize| i32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]]) as f64 * 1e-9;
        Some(Taken {
            did: b[0],
            phase: b[1] as u32,
            bend: [bend(8), bend(12)],
            unit: UNIT * (1u32 << b[3]) as f64,
            bin: b[4] as f64,
            end: (b[5] as usize, b[6] as f64),
            joined: &b[16..24],
            values: &b[HEAD..HEAD + 3 * n],
        })
    }

    pub fn is_empty(&self) -> bool {
        self.values.is_empty()
    }

    fn bin_value(&self, bin: usize) -> f64 {
        self.values.get(3 * bin..3 * bin + 3).map_or(0.0, i24) * self.unit
    }

    fn joins(&self, bin: usize) -> bool {
        self.joined.get(bin / 8).is_some_and(|b| b >> (bin % 8) & 1 != 0)
    }

    /// To take off at `us` behind the start of the first bin, A.
    pub fn at(&self, us: f64) -> f64 {
        let x = us / self.bin;
        let bin = x as usize;
        if bin > self.end.0 || (bin == self.end.0 && us - bin as f64 * self.bin > self.end.1) {
            return 0.0;
        }
        // On the line between the middles of two bins, or the value of its own.
        let right = x - bin as f64 >= 0.5;
        let k = if right { bin } else { bin.wrapping_sub(1) };
        if !self.joins(k) || k + 1 > self.end.0 || 3 * k + 6 > self.values.len() {
            return self.bin_value(bin);
        }
        let (p, q) = (self.bin_value(k), self.bin_value(k + 1));
        p + (q - p) * (x - 0.5 - k as f64)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_what_the_unit_writes() {
        let mut b = vec![3u8, 7, 4, 1, 20, 3, 5, 0];
        b.extend(1000i32.to_le_bytes());
        b.extend((-500i32).to_le_bytes());
        b.extend([0b1010, 0, 0, 0, 0, 0, 0, 0]);
        for v in [5i32, 10, 20, -40] {
            b.extend(&v.to_le_bytes()[..3]);
        }
        let t = Taken::read(&b).unwrap();
        assert_eq!((t.did, t.phase), (3, 7));
        assert!((t.bend[0] - 1e-6).abs() < 1e-15 && (t.bend[1] + 0.5e-6).abs() < 1e-15);
        let at = |us: f64| (t.at(us) * 1e9).round();
        assert_eq!([at(3.0), at(19.9), at(24.0), at(30.0), at(40.0), at(50.0), at(59.0), at(63.0), at(66.0)], [80.0, 80.0, 160.0, 160.0, 240.0, 320.0, 320.0, -640.0, 0.0]);
        assert!(Taken::read(&b[..30]).is_none() && Taken::read(&[]).is_none());
    }
}
