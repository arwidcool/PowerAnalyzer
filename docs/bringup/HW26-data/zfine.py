# LOW zero (K1 open) over fine voltages, up then down: where the INA240 input current jumps, and how far the zero wanders.
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
def raw():
    r = cmd("cal step low 1", 3, "raw"); t = time.perf_counter()
    while not (m := re.search(r"raw (-?\d+) nA", r)):
        r += s.read(400).decode("utf-8", "replace")
        if time.perf_counter() - t > 3: raise SystemExit("no capture: " + r)
        if time.perf_counter() - t > 1: s.write(b"\r"); time.sleep(.05)
    return int(m[1]) / 1e3
if lab("get", "korad_ka3005ps", "output") != "true": lab("set", "korad_ka3005ps", "output", "true", "--confirmed"); time.sleep(4)
t0 = time.time()
try:
    for c in ("vout 0", "k1 0", "sense 0", "range low", "iset ma 20"): cmd(c)
    cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None); cmd("range low", .3, None)
    if "refused" in r: raise SystemExit(r)
    up = [1, 2, 2.4, 2.5, 2.6, 2.7, 2.8, 2.9, 3, 3.1, 3.2] + [3.24 + k * .02 for k in range(12)] + [3.5, 3.6, 4, 4.6, 4.8, 5, 5.2, 5.5]
    for n, L in (("up", up), ("down", up[::-1]), ("up", [3.2, 3.3, 3.34, 3.4, 5]), ("from 0", [0, 3.3, 0, 3.36, 0, 5])):
        for v in L: cmd(f"vout {v:.2f}"); time.sleep(.6); print(f"{time.time()-t0:5.0f} s {n:6} {v:.2f} V {raw():8.3f} uA", flush=True)
finally:
    for c, w in (("rails", .5), ("vout 0", .6), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): r = one(cmd(c, w, None)); print(r[:200] if c == "rails" else "", end="", flush=True)
    lab("set", "korad_ka3005ps", "output", "false", "--confirmed")
