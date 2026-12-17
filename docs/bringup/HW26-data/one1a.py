import re, sys
s = open("snapon.py", encoding="utf-8").read().split("good = n = 0")[0].replace('__file__.replace("\\\\", "/").rsplit("/", 1)[0]', '"."'); exec(s)
try:
    KP("load_on", "false"); KP("mode", "CV"); lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "autorange_dci", "false"); lab("set", "keithley_2000", "range_dci", "3")
    for c in ("vout 0", "k1 0", "sense 0", "range auto"): cmd(c)
    up(); cmd("iset ma 1000"); cmd("vout 10"); time.sleep(1.5); print(one(cmd("ads", .5, None))[:200]); print(one(cmd("rails", .5, None))[:400], flush=True); KP("cv_set", 5); KP("load_on", "true")
    r = cmd("faults", .8, None); print(repr(r[-500:]), flush=True); print("amps", amps(), flush=True); print(one(cmd("ads", .5, None))[:200]); print(one(cmd("rails", .5, None))[:400]); print(one(cmd("fold", .5, None))); print(one(cmd("supply", .5, None))[:300], flush=True)
finally:
    KP("load_on", "false")
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    KP("mode", "CC"); KP("cc_set", .1)
