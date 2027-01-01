"""Runs every Python program of the programming manual against the stand-in of python/tests: python manual/examples.py"""
import os
import re
import sys
import tempfile
import threading
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
PY = os.path.join(HERE, "..", "..", "python")
sys.path[:0] = [PY, os.path.join(PY, "tests")]
import poweranalyzer  # noqa: E402
import standin  # noqa: E402

ANSWERS = {"*OPC?": "1", "CURR:LIM:STAT?": "NONE", "DIG:I2C:SCAN?": "60,104", "DIG:UART:READ?": "0,0,4F4B0D0A"}
TAKEN = ("*WAI", "APER", "SEQ:", "BATT:", "TRIG:", "DIG:", "CURR:LIM:MODE")


class Unit(standin.StandIn):
    """Takes the commands the package itself does not use. manual.test.mjs holds their names against the firmware."""

    def _unit(self, unit, errors):
        head = unit.partition(" ")[0].upper()
        if head in ANSWERS:
            return ANSWERS[head]
        if head.startswith(TAKEN):
            return None
        return super()._unit(unit, errors)


def programs():
    for name in ("00-front", "40-python", "50-examples"):
        with open(os.path.join(HERE, "content-prog", name + ".md"), encoding="utf-8") as f:
            title = ""
            for m in re.finditer(r"^### ([^\n]+)|^```\n(.*?)^```", f.read(), re.S | re.M):
                title = m[1] or title
                if m[2] and re.search(r"\b(import|pa\.|rec\.|with )", m[2]):
                    yield "%s, %s" % (name, title), m[2]


def main():
    unit, real, bad = Unit(), poweranalyzer.connect, 0
    poweranalyzer.connect = lambda host, *a, **k: real("127.0.0.1", unit.port, unit.stream_port)
    for name, code in programs():
        unit.output, unit.load, unit.faults = False, 1e-3, []
        space = {"poweranalyzer": poweranalyzer}
        if "def test_" in code:
            unit.load = 3e-6
            code += "\npa = poweranalyzer.connect('')\ntest_sleep_current(pa)\npa.off()\n"
        elif "connect(" not in code:
            space["pa"] = poweranalyzer.connect("")
        if "rec." in code and "rec =" not in code:
            space["pa"].on()
            space["rec"] = space["pa"].record(0.5)
        if "while not pa.faults()" in code:
            threading.Timer(2.5, lambda: unit.faults.append((33, "Over-voltage"))).start()
        code = re.sub(r"record\((?:5|10|20|60)\b", "record(1", code)
        with tempfile.TemporaryDirectory() as d:
            was = os.getcwd()
            os.chdir(d)
            try:
                exec(compile(code, name, "exec"), space)
                print("ok   " + name, flush=True)
            except Exception:
                bad += 1
                print("FAIL " + name, flush=True)
                traceback.print_exc(limit=-2)
            finally:
                os.chdir(was)
    unit.close()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
