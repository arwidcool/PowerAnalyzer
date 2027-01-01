"""Min and max are those of the app: a point is one sample in the order of older firmware, two in today's."""
import struct
import unittest

from poweranalyzer.recording import Recording


def frame(seq, sps, channels, codes):
    n = len(codes)
    h = struct.pack("<IHHIIIIHHIIIII", 0x31534150, 1, 64, 64 + 3 * n, seq, 1, seq * n, n, 0x10, 0, 0, 0, sps, 0)
    return h + bytes(4) + struct.pack("<II", 64, 64 + 2 * n) + bytes(4) + struct.pack("<%dH" % n, *codes) + bytes(channels)


class Points(unittest.TestCase):
    def test_highest(self):
        def amps(c):
            return (c * 2.5e6 / 65536 - 50080) * 1e-6 / 4000
        for sps, peak in ((800000, amps(40000)), (1000000, (amps(40000) + amps(20000)) / 2)):
            # one sample stands out
            volts = [k % 2 == 1 if sps == 800000 else k % 10 in (3, 7) for k in range(1000)]
            codes = [30000 if volts[k] else 40000 if k == 500 else 20000 for k in range(1000)]
            data = b"".join(frame(s, sps, [3 if v else 0 for v in volts], codes) for s in range(4))
            f = Recording({}, data).figures()
            self.assertAlmostEqual(f["max_current"] / peak, 1.0, 9, sps)
            self.assertAlmostEqual(f["min_current"] / amps(20000), 1.0, 9, sps)


if __name__ == "__main__":
    unittest.main()
