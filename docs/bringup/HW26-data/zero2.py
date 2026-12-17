# Zero-load table, K1 open, on the firmware's own points ('cal pts'): HIGH and MID, then LOW after 3 s (its zero creeps after a step). Saves.
import re, sys, os
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
bad = []
try:
    for c in ("vout 0", "k1 0", "sense 0", "range high", "iset ma 100"): cmd(c)
    print(one(cmd("cal pts", .5, None)), flush=True)
    r = cmd("cal show zl", 1.5, None); pts = [(int(a), float(b)) for a, b in re.findall(r"(\d+) +(\d+\.\d+) +-?\d+ +-?\d+ +-?\d+\r", r)]; print(len(pts), "points", [v for _, v in pts], flush=True)
    if [k for k, _ in pts] != list(range(len(pts))) or len(pts) < 40: raise SystemExit("point list not read whole")
    cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None)
    if "refused" in r: raise SystemExit(r)
    for k, v in pts:
        cmd("range high"); cmd(f"vout {v:.3f}"); time.sleep(.4); out = []
        for g, rest in ((("high", .05), ("mid", .05)) if os.environ.get("NOLOW") else (("high", .05), ("mid", .05), ("low", 3))):
            cmd("range " + g, .1, None); time.sleep(rest); m = None
            for n in range(3):
                a = cmd(f"cal step zl {g} {k}", 2, " mV\r"); m = re.search(r"zl (\w+) \[(\d+)\] (-?\d+) nA at (\d+) mV", a)
                if m and m[1] == g and int(m[2]) == k: break
                m = None
            out.append(f"{g} {m[3]} nA" if m else f"{g} FAILED {one(a)[-60:]}"); bad += [] if m else [(k, g)]
        print(k, f"{v:.3f} V", "  ".join(out), flush=True)
    print("failed:", bad, flush=True)
    if not bad: print(one(cmd("cal save", 2, "at saved")), flush=True)
finally:
    for c, w in (("vout 0", .6), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
