# One range bounce with the KP184 at 35 mA, sample by sample. 12-16
import re, sys, time
src = open(__file__.replace("kpbounce", "kpwave"), encoding="utf-8").read().split("\ntry:")[0].replace('"kpwave"', '"kpbounce"').replace('"rangeload"), enc', '"rangeload"), enc'); exec(src)
try:
    kp("load_on", "false"); kp("mode", "CC")
    for c in ("clear", "vout 0", "range auto", "iset ma 1000"): cmd(c)
    cmd("range extend 1", .5, None); cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); cmd("k1 1", .6, None); cmd("vout 12", .8, None)
    kp("cc_set", "0.045"); kp("load_on", "true"); time.sleep(.5); got = 0
    for k in range(25):
        w = wave(); p = [(float(a), int(c), float(m) * (1e-3 if u == "uA" else 1)) for a, c, m, u in re.findall(r"\d+\s+([\d.]+) us\s+IN([012])\s+\d+\s+[\d.]+ V\s+(-?[\d.]+) (mA|uA)", w)]
        v = [(float(a), float(m)) for a, m in re.findall(r"\d+\s+([\d.]+) us\s+IN3\s+\d+\s+[\d.]+ V\s+(-?[\d.]+) V", w)]
        if len({x[1] for x in p}) > 1:
            open(f"D:/pio-build/tmp/bounce{got}.txt", "w", encoding="utf-8").write(w); got += 1; print("capture", k, {c: sum(x[1] == c for x in p) for c in (0, 1, 2)}, flush=True)
            if got == 1:
                ch = [i for i in range(1, len(p)) if p[i][1] != p[i-1][1]]; i0 = max(0, ch[0] - 8)
                for i in range(i0, min(len(p), i0 + 420)):
                    if i in ch or i - 1 in ch or i - 2 in ch or i % 8 == 0: print(f"{p[i][0]-p[i0][0]:8.2f} us  {['LOW','MID','HIGH'][p[i][1]]:4} {p[i][2]:9.3f} mA   OUT+ {v[min(i, len(v)-1)][1]:.3f}", flush=True)
            if got >= 3: break
finally:
    print("load off:", kp("load_on", "false"), flush=True)
    for c, w in (("range extend", .3), ("vout 0", .6), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .3)): print(f"[{c}]", " ".join(cmd(c, w, None).split())[:160], flush=True)
