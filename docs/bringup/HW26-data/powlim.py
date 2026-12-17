# F22 LDO power limit: KP184 in CV holds OUT+ low, Keithley in series reads amps. PASS: LDO at 5 W or the set limit, no trip, output on.
#   powlim.py SET_MA VOLT VOLT ...      each point about 6 s
import re, sys
s = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/snapon.py", encoding="utf-8").read().split("good = n = 0")[0]; exec(s)
A = sys.argv[:] if len(sys.argv) > 2 else A
good = n = 0; SET = int(A[1])
try:
    KP("load_on", "false"); KP("mode", "CV"); lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "autorange_dci", "false"); lab("set", "keithley_2000", "range_dci", "3")
    for c in ("vout 0", "k1 0", "sense 0", "range auto"): cmd(c)
    up(); cmd(f"iset ma {SET}"); t = trips()
    for v in map(float, A[2:]):
        KP("cv_set", v); cmd(f"vout {v + 2.5:.2f}"); time.sleep(.5); KP("load_on", "true"); time.sleep(3)
        a = amps(); o = one(cmd("ads", .5, None)); p = one(cmd("power", .4, None)); t2 = trips()
        m = re.search(r"current limit (\d+) of", p); lim = int(m[1]) if m else -1; ok = t2 == t and abs(a - lim) < 10 + lim * .01; n += 1; good += ok
        print(f"KP {v} V: Keithley {a:8.1f} mA", "ok" if ok else "FAIL", "|", p[:150], "|", o[:120], flush=True)
        KP("load_on", "false"); time.sleep(.5); print("   load off:", one(cmd("power", .4, None))[:120], flush=True)
        if t2 != t: raise SystemExit("TRIP " + one(cmd("faults", .4, None))[-200:])
    print(f"{good} of {n} pass", flush=True)
finally:
    KP("load_on", "false")
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    KP("mode", "CC"); KP("cc_set", .1)
