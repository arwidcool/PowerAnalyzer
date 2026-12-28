import json
import math
import os
import struct
import subprocess
import tempfile
import unittest

import standin

import poweranalyzer
from poweranalyzer.stream import Framer


class WithUnit(unittest.TestCase):
    def setUp(self):
        self.sim = standin.StandIn()
        self.addCleanup(self.sim.close)
        self.pa = poweranalyzer.connect("127.0.0.1", self.sim.port, self.sim.stream_port, timeout=5)
        self.addCleanup(self.pa.close)
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)


class Frames(unittest.TestCase):
    def test_bytes_of_pa_proto(self):
        # pa-proto lib.rs, a_frame_without_logic_is_the_same_bytes_as_before: written out by hand there.
        want = bytearray(70)
        want[0:4] = b"PAS1"
        want[6], want[8], want[12], want[24], want[26] = 64, 70, 7, 2, 0x11
        want[40:44] = struct.pack("<I", 800000)
        want[52], want[56], want[66], want[69] = 64, 68, 1, 3
        got = standin.encode_frame(7, [0, 1], bytes([0, 3]), run=0, hflags=0x11)
        self.assertEqual(got, bytes(want))

    def test_any_pieces_and_garbage(self):
        frames = [standin.frame(k, 3.3, 1e-3) for k in range(3)]
        longer = bytearray(frames[1]) + bytes(4)  # the length is in the header
        struct.pack_into("<I", longer, 8, len(longer))
        data = b"noise" + frames[0] + bytes(longer) + b"xx" + frames[2]
        framer, got = Framer(), []
        for i in range(0, len(data), 777):
            framer.feed(data[i:i + 777])
            got.extend(framer.frames())
        self.assertEqual([len(f) for f in got], [6232, 6236, 6232])
        self.assertEqual(framer.resync, 1)


class Control(WithUnit):
    def test_settings(self):
        pa = self.pa
        pa.voltage, pa.current_limit = 3.3, 0.1
        self.assertEqual((pa.voltage, pa.current_limit, pa.max_voltage), (3.3, 0.1, 15.2))
        for r in ("low", "mid", "high", "auto"):
            pa.range = r
            self.assertEqual(pa.range, r)
        self.assertIn("PowerAnalyzer", pa.identify())
        with self.assertRaises(ValueError):
            pa.range = "wide"
        with self.assertRaises(ValueError):
            pa.voltage = float("nan")

    def test_refusal_is_the_units_answer_and_nothing_is_raised(self):
        with self.assertRaises(poweranalyzer.UnitError) as e:
            self.pa.voltage = 20
        self.assertEqual(str(e.exception), "VOLT 20: Data out of range (-222)")
        self.assertEqual(self.pa.voltage, 1.0)
        with self.assertRaises(poweranalyzer.UnitError):
            self.pa.send("NOPE?")
        self.assertEqual(self.pa.voltage, 1.0)  # the link goes on
        self.assertFalse([x for x in self.sim.lines if "MAX " in x or "PROT" in x])

    def test_output_and_readings(self):
        self.pa.voltage = 3.3
        with self.pa.powered():
            self.assertTrue(self.pa.output)
            v, a, w = self.pa.measure()
            self.assertEqual((v, a), (3.3, 1e-3))
            self.assertAlmostEqual(w, 3.3e-3)
            self.assertEqual(self.pa.measure_current(), 1e-3)
            self.assertEqual(self.pa.measure_voltage(), 3.3)
            self.assertAlmostEqual(self.pa.measure_power(), 3.3e-3)
        self.assertFalse(self.pa.output)

    def test_off_after_an_error_and_on_a_lost_link(self):
        for error in (KeyError, KeyboardInterrupt):
            with self.assertRaises(error):
                with self.pa.powered():
                    raise error
            self.assertFalse(self.sim.output)
        self.pa.on()
        self.pa.scpi._s.close()
        self.pa.off()
        self.assertFalse(self.sim.output)

    def test_faults(self):
        self.assertEqual(self.pa.faults(), [])
        self.sim.faults = [(3, "Over current"), (7, "Temperature")]
        self.assertEqual(self.pa.faults(), [(3, "Over current"), (7, "Temperature")])
        with self.assertRaises(poweranalyzer.PowerAnalyzerError):
            self.pa.record(0.1)
        with self.assertRaises(poweranalyzer.UnitError):
            self.pa.on()
        self.pa.clear_faults()
        self.assertEqual(self.pa.faults(), [])


class Records(WithUnit):
    def check(self, rec, amps, volts, seconds):
        self.assertEqual(rec.problems, [])
        f = rec.figures()
        self.assertAlmostEqual(f["seconds"], seconds, delta=0.0003)
        self.assertLess(abs(rec.mean_current / amps - 1), 0.01)
        self.assertLess(abs(rec.max_current / amps - 1), 0.01)
        self.assertLess(abs(rec.min_current / amps - 1), 0.01)
        self.assertLess(abs(rec.mean_voltage - volts), 0.001)
        self.assertLess(abs(rec.charge / (amps * seconds) - 1), 0.01)
        self.assertLess(abs(rec.energy / (amps * volts * seconds) - 1), 0.01)
        self.assertLess(abs(rec.mean_power / (amps * volts) - 1), 0.01)

    def test_memory_file_and_load(self):
        self.pa.voltage = 3.3
        path = os.path.join(self.dir.name, "r.pacap")
        for load in (3e-6, 1e-3, 0.5):
            self.sim.load = load
            with self.pa.powered():
                rec = self.pa.record(0.2)
            if load > 1e-5:
                self.check(rec, load, 3.3, 0.2)
            else:
                self.assertLess(rec.mean_current, 5e-6)
        with self.pa.powered():
            self.check(self.pa.record(0.2, path), 0.5, 3.3, 0.2)
            with self.assertRaises(FileExistsError):
                self.pa.record(0.1, path)
        back = poweranalyzer.load(path)
        self.check(back, 0.5, 3.3, 0.2)
        copy = os.path.join(self.dir.name, "copy.pacap")
        back.save(copy)
        rec.save(copy + "2.pacap")
        self.check(poweranalyzer.load(copy + "2.pacap"), 0.5, 3.3, 0.2)
        with self.assertRaises(FileExistsError):
            back.save(copy)
        t, a, v = back.samples()
        self.assertEqual(len(a), back.figures()["samples"])
        self.assertTrue(all(x < y for x, y in zip(t, t[1:])))
        self.assertLess(t[-1], 0.2003)

    def test_the_output_must_be_on(self):
        with self.assertRaises(poweranalyzer.RecordingError):
            self.pa.record(0.1)

    def test_lost_samples_give_no_figure(self):
        self.sim.lose_at = 30
        with self.pa.powered():
            rec = self.pa.record(0.2)
        self.assertEqual(rec.figures()["lost_seconds"], 0.005)
        with self.assertRaisesRegex(poweranalyzer.RecordingError, "lost"):
            rec.mean_current

    def test_over_range_gives_no_figure(self):
        self.pa.range = "low"
        self.sim.load = 0.01
        with self.pa.powered():
            rec = self.pa.record(0.1)
        self.assertTrue(rec.figures()["over_range"])
        with self.assertRaisesRegex(poweranalyzer.RecordingError, "over range"):
            rec.max_current

    def test_closed_stream(self):
        self.sim.cut_after = 5
        with self.assertRaises(poweranalyzer.LinkError):
            with self.pa.powered():
                self.pa.record(0.5)
        self.assertFalse(self.sim.output)

    def test_not_a_recording(self):
        p = os.path.join(self.dir.name, "x")
        with open(p, "wb") as f:
            f.write(b"PACAV1\n{}\n")
        with self.assertRaises(poweranalyzer.RecordingError):
            poweranalyzer.load(p)

    @unittest.skipUnless(os.environ.get("PA_TEST_EXE"), "set PA_TEST_EXE to the pa-test program")
    def test_same_figures_as_the_app(self):
        self.pa.voltage, self.sim.load = 3.3, 0.0123
        path = os.path.join(self.dir.name, "r.pacap")
        with self.pa.powered():
            rec = self.pa.record(0.3, path)
        # the file runs to the last whole frame
        whole = poweranalyzer.load(path)
        whole._seconds = None
        ours = whole.figures()
        run = subprocess.run([os.environ["PA_TEST_EXE"], "figures", "--file", path], capture_output=True, text=True, timeout=60,
                             creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        app = json.loads(run.stdout)
        self.assertEqual((app["lost"], app["broken_frames"], app["corrected"]), (0, 0, True))
        for a, b in (("seconds", "seconds"), ("mean_current", "mean_amps"), ("min_current", "min_amps"), ("max_current", "peak_amps"),
                     ("mean_voltage", "mean_volts"), ("charge", "coulombs"), ("energy", "joules")):
            self.assertTrue(math.isclose(ours[a], app[b], rel_tol=1e-4), "%s %r %r" % (a, ours[a], app[b]))


if __name__ == "__main__":
    unittest.main()
