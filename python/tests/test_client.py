"""The client that comes with the app (app/clients/poweranalyzer.py)."""
import importlib.util
import os
import struct
import tempfile
import unittest

PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "app", "clients", "poweranalyzer.py")
spec = importlib.util.spec_from_file_location("pa_client", PATH)
client = importlib.util.module_from_spec(spec)
spec.loader.exec_module(client)


class Blocks(unittest.TestCase):
    def test_a_long_hole_keeps_its_number_of_lost_samples(self):
        lost = 1200100  # 3 s, over 16 bits: the rest is in the last four bytes
        b = struct.pack("<4d6f5HbB2d2H", 0, 0.01, 3.3, 0.033, 0.01, 0.01, 3.3, 3.3, 0.033, 0.033,
                        300, lost & 0xFFFF, lost & 0xFFFF, 0, 0, 0, 0, 1.5, 2.5, lost >> 16, lost >> 16)
        self.assertEqual(len(b), 88)
        with tempfile.TemporaryDirectory() as d:
            rec = object.__new__(client.Recording)
            rec.path = os.path.join(d, "means.pacap")
            with open(rec.path, "wb") as f:
                f.write(b'PACAV1\n{"rows":{"every":1200400}}\n' + b)
            x = next(rec.blocks())
        self.assertEqual((x.samples, x.gap, x.lost, x.skipped, x.not_measured), (300, lost, lost, 0, 0))
        self.assertEqual((x.pause_amps, x.pause_watts), (1.5, 2.5))


if __name__ == "__main__":
    unittest.main()
