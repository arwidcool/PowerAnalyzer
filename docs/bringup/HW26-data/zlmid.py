# Retakes LOW zero-load points A..B (default all), K1 open, then saves.   zlmid.py [A B]
import re, sys, os
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
pts = [k / 2 for k in range(7)] + [3.1 + k / 10 for k in range(15)] + [5 + k / 2 for k in range(21)] + [15.2]; bad = []
try:
    print(one(cmd("cal zl", 1, None))[-40:])
    for c in ("vout 0", "k1 0", "sense 0", "range low", "iset ma 20"): cmd(c)
    cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None); cmd("range low", .3, None)
    if "refused" in r: raise SystemExit(r)
    r = cmd("cal show zl", 1.5, None); PV = [float(b) for a, b in re.findall(r"(\d+) +(\d+\.\d+) +-?\d+ +-?\d+ +-?\d+\r", r)]; print(len(PV), "points", flush=True)
    if len(PV) < 40: raise SystemExit("point list not read whole")
    a0, a1 = (int(A[1]), int(A[2])) if len(A) > 2 else (0, len(PV) - 1)
    for k in range(a0, a1 + 1):
        v = PV[k]
        cmd(f"vout {v:.3f}"); time.sleep(float(os.environ.get("ZL_SETTLE","2.5")))
        for n in range(3):
            a = cmd(f"cal step zl low {k}", 2, " mV\r"); m = re.search(r"zl low \[(\d+)\] (-?\d+) nA at (\d+) mV", a)
            if m and int(m[1]) == k: break
        else: bad.append(k)
        print(k, f"{v:.3f} V", m[2] + " nA at " + m[3] + " mV" if m else "FAILED " + one(a), flush=True)
    print("failed:", bad, flush=True)
    if not bad: print(one(cmd("cal save", 2, "at saved")), flush=True)
finally:
    for c, w in (("vout 0", .6), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
