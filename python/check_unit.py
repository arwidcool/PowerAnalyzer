"""Every function of the package once on the unit. Nothing connected to the output.

    python -u check_unit.py 192.168.1.50

3.3 V, limit 0.1 A or less. Refuses to start with the output on or a fault. Settings are put back at the end."""
import os
import sys
import tempfile
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "python"))
import poweranalyzer  # noqa: E402

failed = []


def check(name, f):
    try:
        print("PASS  %s: %s" % (name, f()), flush=True)
    except Exception as e:
        failed.append(name)
        print("FAIL  %s: %s" % (name, e), flush=True)


def need(ok, text):
    if not ok:
        raise AssertionError(text)
    return text


def main(address):
    host, *ports = address.split(":")
    try:
        pa = poweranalyzer.connect(host, *[int(p) for p in ports])
        if pa.output:
            print("REFUSED: the output is on. Switch it off first.")
            return 2
        if pa.faults():
            print("REFUSED: fault %s. Clear it first." % pa.faults())
            return 2
        was_volts, was_limit, was_range = pa.voltage, pa.current_limit, pa.range
        top = pa.max_voltage
    except poweranalyzer.PowerAnalyzerError as e:
        print("REFUSED: %s" % e)
        return 2
    # Never over what the unit is set to now.
    volts, limit = min(3.3, top), min(0.1, was_limit)
    print("Before: %g V, limit %g A, range %s, output off" % (was_volts, was_limit, was_range), flush=True)
    try:
        run(pa, volts, limit, top)
    finally:
        check("off", lambda: (pa.off(), need(not pa.output, "output off"))[1])

        def restore():
            pa.voltage, pa.current_limit, pa.range = was_volts, was_limit, was_range
            now = (pa.voltage, pa.current_limit, pa.range)
            need(abs(now[0] - was_volts) < 0.002 and abs(now[1] - was_limit) < 0.001 and now[2] == was_range, "settings now %r" % (now,))
            return "%g V, limit %g A, range %s" % now

        check("settings put back", restore)
        pa.close()
    print("%d failed" % len(failed))
    return 1 if failed else 0


def run(pa, volts, limit, top):
    check("identify", lambda: pa.identify().split(",")[0])
    check("max voltage", lambda: "%g V" % top)

    def set_limit():
        pa.current_limit = limit
        return need(abs(pa.current_limit - limit) < 0.001, "%g A" % limit)

    def set_volts():
        pa.voltage = volts
        return need(abs(pa.voltage - volts) < 0.002, "%g V" % volts)

    check("current limit", set_limit)
    check("voltage", set_volts)

    def refused():
        try:
            pa.voltage = top + 1
        except poweranalyzer.UnitError as e:
            need(abs(pa.voltage - volts) < 0.002, "the voltage changed")
            return "refused, %s" % e
        raise AssertionError("%g V was taken" % (top + 1))

    check("voltage over the unit's limit", refused)
    if failed:
        return  # no output with settings that are not the ones asked for

    def on():
        pa.on()
        return need(pa.output, "output on")

    check("on", on)
    if failed:
        return
    time.sleep(2)

    def measure():
        v, a, w = pa.measure()
        need(abs(v - volts) < 0.05, "voltage reads %g V" % v)
        need(abs(a) < 0.001, "current reads %g A with nothing connected" % a)
        return "%.4f V, %.3g A, %.3g W" % (v, a, w)

    check("measure", measure)
    check("measure voltage", lambda: "%.4f V" % pa.measure_voltage())
    check("measure current", lambda: "%.3g A" % pa.measure_current())
    check("measure power", lambda: "%.3g W" % pa.measure_power())
    check("faults", lambda: need(pa.faults() == [], "none"))
    check("clear faults", lambda: (pa.clear_faults(), "done")[1])

    for name in ("low", "mid", "high", "auto"):
        def set_range(name=name):
            pa.range = name
            return need(pa.range == name, name)

        check("range " + name, set_range)
    time.sleep(2)

    def summary(rec):
        f = rec.figures()
        need(f["samples"] > 100000, "%d samples" % f["samples"])
        need(abs(f["mean_voltage"] - volts) < 0.05, "mean %g V" % f["mean_voltage"])
        need(abs(f["mean_current"]) < 0.001, "mean %g A" % f["mean_current"])
        need(not rec.problems, " ".join(rec.problems))
        return "%.2f s, %d samples, mean %.3g A, min %.3g, max %.3g, %.4f V, %.3g C, %.3g J" % (
            f["seconds"], f["samples"], rec.mean_current, rec.min_current, rec.max_current, rec.mean_voltage, rec.charge, rec.energy)

    check("record to memory", lambda: summary(pa.record(2)))
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "check.pacap")
        check("record to a file", lambda: summary(pa.record(2, path)))
        check("load", lambda: summary(poweranalyzer.load(path)))
        check("save", lambda: (poweranalyzer.load(path).save(path + ".copy.pacap"), "%d bytes" % os.path.getsize(path + ".copy.pacap"))[1])
        check("samples", lambda: "%d" % len(poweranalyzer.load(path).samples()[1]))

    def powered():
        pa.off()
        with pa.powered():
            need(pa.output, "not on")
        return need(not pa.output, "on inside, off after")

    check("powered", powered)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
