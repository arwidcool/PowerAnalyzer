# F22 hold: one KP184 CV point for SECONDS, a line per reading: is the power limit steady, or does it go on and off?
#   powhold.py SET_MA VOLT SECONDS [VSET]
import re, sys, time
s = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/snapon.py", encoding="utf-8").read().split("good = n = 0")[0]; exec(s)
try:
    KP("load_on", "false"); KP("mode", "CV"); lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "autorange_dci", "false"); lab("set", "keithley_2000", "range_dci", "3")
    for c in ("vout 0", "k1 0", "sense 0", "range auto"): cmd(c)
    up(); cmd(f"iset ma {A[1]}"); v = float(A[2]); KP("cv_set", v); cmd(f"vout {A[4] if len(A) > 4 else v + 2.5}"); time.sleep(.5); t = trips(); KP("load_on", "true"); t0 = time.time(); k = 0
    while time.time() - t0 < float(A[3]):
        p = one(cmd("power", .3, None)); k += 1
        x = f"Keithley {amps():7.1f} mA, KORAD {lab('get', 'korad_ka3005ps', 'iout')} A" if k % 6 == 1 else ""
        m = re.search(r"LDO ([\d.]+) W.*current limit (\d+) of", p); n = re.search(r"(\d+) times", p)
        print(f"{time.time() - t0:5.1f} s  {m[1] if m else '?'} W  limit {m[2] if m else '?'} mA  count {n[1] if n else '?'}  {x}", flush=True)
    print("trips", trips() - t, "|", one(cmd("ads", .5, None))[:130], flush=True)
finally:
    KP("load_on", "false")
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    KP("mode", "CC"); KP("cc_set", .1)
