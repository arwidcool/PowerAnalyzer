# LOW to MID and back, many times, for rare late switches: 1 V/ms ramp, 5 to 5.4 V, K1 open. Uses rangetime.py's parts. 12-16
src = open(__file__.replace("rangetime3", "rangetime"), encoding="utf-8").read().split("try:")[0]; exec(src)
try:
    for c in ("clear", "vout 0", "k1 0", "range auto", "iset ma 1000"): cmd(c)
    cmd("range limit mid 40", .5, None); cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); cmd("vout 5", .6, None)
    for k in range(N // 50):
        show(f"{k}: up", [one(["vout 5"], "range time", "vout 5.4") for _ in range(50)])
        show(f"{k}: down", [one(["vout 5"], "range time down", "vout 5.4") for _ in range(50)])
finally:
    for c, w in (("range extend", .3), ("acq", .4), ("spi", .2), ("vout 0", .6), ("acq stop", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .3), ("retain", .5)): print(" ".join(cmd(c, w, None).split())[:420], flush=True)
