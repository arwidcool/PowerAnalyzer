"""The fixture, run by pytest in a process of its own. Skipped without pytest."""
import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest

import standin

HERE = os.path.dirname(os.path.abspath(__file__))
INNER = """
def test_ok(pa):
    pa.voltage = 3.3
    pa.on()
    rec = pa.record(0.1)
    assert rec.mean_current < 5e-6

def test_raises(pa):
    pa.on()
    raise RuntimeError("boom")

def test_after(pa):
    assert not pa.output
"""


@unittest.skipUnless(importlib.util.find_spec("pytest"), "pytest is not installed")
class Plugin(unittest.TestCase):
    def run_pytest(self, sim, *extra):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "test_inner.py"), "w") as f:
                f.write(INNER)
            env = dict(os.environ, PYTHONPATH=os.path.dirname(HERE), PYTEST_DISABLE_PLUGIN_AUTOLOAD="1")
            env.pop("PA_UNIT", None)
            return subprocess.run([sys.executable, "-m", "pytest", "-p", "poweranalyzer.pytest_plugin", "-q", "-p", "no:cacheprovider", d, *extra],
                                  capture_output=True, text=True, timeout=120, env=env, cwd=d,
                                  creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))

    def test_fixture(self):
        sim = standin.StandIn()
        self.addCleanup(sim.close)
        sim.load = 3e-6
        r = self.run_pytest(sim, "--pa-unit", sim.address)
        self.assertIn("1 failed, 2 passed", r.stdout, r.stdout + r.stderr)
        self.assertFalse(sim.output)

    def test_an_output_that_is_on_is_left_alone(self):
        sim = standin.StandIn()
        self.addCleanup(sim.close)
        sim.output = True
        r = self.run_pytest(sim, "--pa-unit", sim.address)
        self.assertIn("already on", r.stdout)
        self.assertTrue(sim.output)


if __name__ == "__main__":
    unittest.main()
