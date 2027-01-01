"""Frames that are gone are counted as in the app (pa-proto lib.rs, the same cases and numbers)."""
import os
import struct
import sys
import unittest

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")]
from standin import encode_frame  # noqa: E402
from poweranalyzer.decode import Decoder  # noqa: E402


def frame(seq, n, t_us):
    b = bytearray(encode_frame(seq, [5] * n, bytes(n), sps=800000))
    struct.pack_into("<I", b, 44, t_us)
    return bytes(b)


class Lost(unittest.TestCase):
    def lost(self, *frames):
        d = Decoder()
        return round(sum(b.lost_seconds for f in frames for b in d.push(f)) * 800000)

    def test_frames_gone_before_an_idle_one(self):
        self.assertEqual(self.lost(frame(1, 8, 100), frame(5, 0, 140)), 24)
        self.assertEqual(self.lost(frame(1, 8, 100), frame(5, 0, 200130)), 8)
        self.assertEqual(self.lost(frame(1, 8, 100), frame(2, 0, 110), frame(5, 0, 300110)), 0)
        self.assertEqual(self.lost(frame(1, 8, 0xFFFFFFFF - 19), frame(5, 0, 20)), 24)


if __name__ == "__main__":
    unittest.main()
