# Voltage with a load and after current limit: Keithley DCV (LO lead carries the current, about 45 mohm) and the board's own OUT+ reading.
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
KP = lambda i, v: lab("set", "kunkin_kp184", i, str(v), "--confirmed")
def kv(): return sum(float(lab("get", "keithley_2000", "fetch")) for _ in range(4)) / 4
def ads():
    for _ in range(8):
        m = re.search(r"OUT\+ (\d+\.\d+) V", one(cmd("ads", .5, None)))
        if m: return float(m[1])
        time.sleep(.3)
    return 0
def show(w): print(f"{w:34} Keithley {kv():.5f} V  board {ads():.5f} V", flush=True)
try:
    KP("load_on", "false"); KP("mode", "CC"); KP("cc_set", .1); lab("set", "keithley_2000", "function", "DCV"); lab("set", "keithley_2000", "autorange_dcv", "true")
    for c in ("vout 0", "k1 0", "sense 0", "range auto", "clear", "iset ma 1500"): cmd(c)
    cmd("en lmr 1", .7, None); cmd("en cos 1", 1, None); cmd("acq start", .5, None); cmd("k1 1", .5, None); cmd("vout 6"); time.sleep(3); show("6 V, no load")
    for a in (.1, .3, 1.0):
        KP("cc_set", a); KP("load_on", "true"); time.sleep(2.5); show(f"load {a} A"); time.sleep(2.5); show(f"load {a} A, 3 s later"); KP("load_on", "false"); time.sleep(2); show("load off")
    cmd("iset ma 200"); time.sleep(.5); KP("cc_set", .4); KP("load_on", "true"); time.sleep(3); show("limit 200 mA, load 0.4 A"); time.sleep(2); KP("load_on", "false"); time.sleep(.3); show("load off, 0.3 s"); time.sleep(3); show("load off, 3 s")
    print(one(cmd("faults", .5, None))[:260], flush=True)
finally:
    KP("load_on", "false"); lab("set", "keithley_2000", "function", "DCI")
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    KP("cc_set", .1)
