# Hard load switch-on: 10 V set, KP184 in CV snaps on. PASS only when the Keithley reads the limit current and no trip is logged.
#   snapon.py REPEATS MA MA ...
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
KP = lambda i, v: lab("set", "kunkin_kp184", i, str(v), "--confirmed"); amps = lambda: float(lab("get", "keithley_2000", "fetch")) * 1e3
def trips():   # read until two replies agree: a cut reply once looked like a trip
    last = None
    for _ in range(8):
        m = re.search(r"trips (\d+), reads", one(cmd("fold", .4, None)))
        if m and m[1] == last: return int(last)
        last = m[1] if m else None
    raise SystemExit("trip count not read")
def up():
    cmd("vout 0", .5); cmd("clear"); cmd("en lmr 1", 1.5, None); r = ""
    for _ in range(5):
        r = one(cmd("en cos 1", 1, None))
        if "refused" not in r: break
        print("   ", r[:110], flush=True); time.sleep(1)
    cmd("acq start", .5, None); k = one(cmd("k1 1", .5, None))
    if "try again" in k: time.sleep(.5); k = one(cmd("k1 1", .5, None))
    if "refused" in k: raise SystemExit("K1: " + k[:120])
good = n = 0
try:
    KP("load_on", "false"); KP("mode", "CV"); lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "autorange_dci", "false")
    for c in ("vout 0", "k1 0", "sense 0", "range auto", "iset ma 20"): cmd(c)
    up(); print(one(cmd("fold", .4, None))[:170], flush=True); t = trips()
    for ma in map(int, A[2:]):
        lab("set", "keithley_2000", "range_dci", "0.1" if ma < 100 else "1")
        for k in range(int(A[1])):
            v = (8, 5, 3)[k % 3]; cmd(f"iset ma {ma}"); cmd("vout 10"); time.sleep(1 if ma >= 50 else 1.5); KP("cv_set", v); KP("load_on", "true"); time.sleep(1.2)
            a = [amps() for _ in range(2)]; t2 = trips(); ok = t2 == t and abs(a[1] - ma) < 1.5; n += 1; good += ok
            print(f"limit {ma:4} mA, KP holds {v} V: Keithley {a[0]:8.3f} {a[1]:8.3f} mA", "ok" if ok else "FAIL", "TRIP " + one(cmd("faults", .4, None))[-70:] if t2 != t else "", flush=True)
            KP("load_on", "false"); cmd("vout 0", .3)
            if t2 != t: t = t2; up()
    print(f"{good} of {n} pass", flush=True)
finally:
    KP("load_on", "false")
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    lab("set", "keithley_2000", "range_dci", "3"); KP("mode", "CC"); KP("cc_set", .1)
