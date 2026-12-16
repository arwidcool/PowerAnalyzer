# Run 27.27 again (it passed on the original board): 10 V set, range high, guard on, KP184 CV 8 V then 5 V. Keithley amps in series now.
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
KP = lambda i, v: lab("set", "kunkin_kp184", i, str(v), "--confirmed"); amps = lambda: float(lab("get", "keithley_2000", "fetch")) * 1e3
def up():
    cmd("clear"); cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None); print("  ", one(cmd("k1 1", .5, None))[:90], flush=True)
try:
    KP("load_on", "false"); KP("mode", "CV"); lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "autorange_dci", "false"); lab("set", "keithley_2000", "range_dci", "1")
    if lab("get", "korad_ka3005ps", "output") != "true": lab("set", "korad_ka3005ps", "output", "true", "--confirmed"); time.sleep(5)
    for c in ("vout 0", "k1 0", "sense 0", "range high"): cmd(c)
    up(); print(one(cmd("fold", .4, None))[:170], flush=True)
    for ma in (100, 50, 20):
        cmd(f"iset ma {ma}"); cmd("vout 10"); time.sleep(1.2); KP("cv_set", 8); KP("load_on", "true")
        for v in (8, 5):
            KP("cv_set", v); time.sleep(.8); a = [amps() for _ in range(3)]; f = one(cmd("faults", .4, None)); trip = "ilim_trip" in f.split("counts")[0]
            print(f"limit {ma} mA, KP holds {v} V: Keithley {a[0]:.3f} {a[1]:.3f} {a[2]:.3f} mA  KP {lab('get', 'kunkin_kp184', 'v_meas')} V", "TRIP " + f[f.find('log'):][:70] if trip else "no trip", flush=True)
            if trip: break
        KP("load_on", "false"); cmd("vout 0", .5)
        if trip: up()
finally:
    KP("load_on", "false")
    for c, w in (("faults", .4), ("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): r = one(cmd(c, w, None)); print(r[:170] if c == "faults" else "", end="", flush=True)
    KP("mode", "CC"); KP("cc_set", .1); print(flush=True)
