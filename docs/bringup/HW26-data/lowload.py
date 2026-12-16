# Loads the LOW line, then retakes the LOW zero table with it, K1 open.   lowload.py PPM NA
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
pts = [k / 2 for k in range(7)] + [3.1 + k / 10 for k in range(15)] + [5 + k / 2 for k in range(21)] + [15.2]; bad = []
try:
    for c in ("vout 0", "k1 0", "sense 0", "range low", "iset ma 20"): cmd(c)
    for f, v in (("log", A[1]), ("loo", A[2])): cmd(f"cal set {f} {v}", .5, None)
    r = one(cmd("cal show", .5, None)); m = re.search(r" low (\S+) ppm (\S+)", r); print("low line", m and m.groups(), flush=True)
    if not m or abs(int(m[1]) - int(A[1])) > 1 or int(m[2]) != int(A[2]): raise SystemExit("line not taken: " + r)
    cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None); cmd("range low", .3, None)
    if "refused" in r: raise SystemExit(r)
    for k, v in enumerate(pts):
        cmd(f"vout {v:.2f}"); time.sleep(.7)
        for n in range(3):
            a = cmd(f"cal step zl low {k}", 2, " mV\r"); m = re.search(r"zl low \[(\d+)\] (-?\d+) nA at (\d+) mV", a)
            if m and int(m[1]) == k: break
        else: bad.append(k)
        print(k, f"{v:.2f} V", m[2] + " nA" if m else "FAILED " + one(a), flush=True)
    print("failed:", bad, flush=True)
    if not bad: print(one(cmd("cal save", 2, "at saved")), flush=True)
finally:
    for c, w in (("vout 0", .6), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
