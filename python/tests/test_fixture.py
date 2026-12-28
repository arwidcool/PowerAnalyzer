"""The fixture's own steps, without pytest: a small stand-in for the few names the plugin uses."""
import importlib
import sys
import types
import unittest

import standin


class Stop(Exception):
    pass


def load_plugin():
    fake = types.ModuleType("pytest")

    def stop(*a, **k):
        raise Stop(a[0])

    fake.fixture, fake.skip, fake.fail = (lambda f: f), stop, stop
    real = sys.modules.get("pytest")
    sys.modules["pytest"] = fake
    try:
        sys.modules.pop("poweranalyzer.pytest_plugin", None)
        return importlib.import_module("poweranalyzer.pytest_plugin")
    finally:
        sys.modules.pop("poweranalyzer.pytest_plugin", None)
        if real:
            sys.modules["pytest"] = real
        else:
            del sys.modules["pytest"]


def request(address):
    return types.SimpleNamespace(config=types.SimpleNamespace(getoption=lambda name: address))


class Fixture(unittest.TestCase):
    def setUp(self):
        self.plugin = load_plugin()
        self.sim = standin.StandIn()
        self.addCleanup(self.sim.close)

    def test_off_at_the_end(self):
        g = self.plugin.pa(request(self.sim.address))
        next(g).on()
        self.assertTrue(self.sim.output)
        with self.assertRaises(StopIteration):
            next(g)
        self.assertFalse(self.sim.output)

    def test_off_after_an_exception(self):
        g = self.plugin.pa(request(self.sim.address))
        next(g).on()
        with self.assertRaises(RuntimeError):
            g.throw(RuntimeError("boom"))
        self.assertFalse(self.sim.output)

    def test_an_output_that_is_on_is_left_alone(self):
        self.sim.output = True
        with self.assertRaisesRegex(Stop, "already on"):
            next(self.plugin.pa(request(self.sim.address)))
        self.assertTrue(self.sim.output)
        self.assertNotIn("OUTP OFF", self.sim.lines)

    def test_no_address_skips(self):
        with self.assertRaisesRegex(Stop, "PA_UNIT"):
            next(self.plugin.pa(request(None)))


if __name__ == "__main__":
    unittest.main()
