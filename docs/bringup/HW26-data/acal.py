# OUT_DIV readback (slow ADC, mean of 256) against the Keithley over the whole output: makes and saves the ads1 line and table.
#   acal.py OUT.csv FROM_CODE STEP [load]
import re, struct, sys, zlib
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
def raw(w):
    r = cmd(f"cal step {w} 1", 3, "raw"); t = time.perf_counter()
    while not (m := re.search(r"raw ([\d.]+) V", r)):
        r += s.read(400).decode("utf-8", "replace")
        if time.perf_counter() - t > 3: raise SystemExit("no capture: " + r)
        if time.perf_counter() - t > 1: s.write(b"\r"); time.sleep(.05)
    return float(m[1]) * 8e6
def sure(c, want):
    for _ in range(8):
        r = cmd(c, .15, want)
        if want in r: return
    raise SystemExit(f"{c}: {r}")
P = []
try:
    for c in ("vout 0", "k1 0", "sense 0", "range high", "iset ma 100"): cmd(c)
    cmd("en lmr 1", .7, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); cmd("k1 1", .5, None)
    for c in range(int(A[2]), 63937, int(A[3])):
        cmd(f"vset raw {c}"); time.sleep(.25); k1 = keith(); a = raw("ads1"); k2 = float(lab("get", "keithley_2000", "fetch"))
        if abs(k2 * 1e6 - a) > 3e5: raise SystemExit(f"output not on: Keithley {k2}, slow ADC {a}")
        P.append((a, (k1 + k2) / 2 * 1e6)); open(A[1], "a" if len(P) > 1 else "w").write(f"{c},{a:.0f},{P[-1][1]:.0f}\n"); print(c, f"{P[-1][1]/1e6:.6f} V, slow ADC {a - P[-1][1]:+.0f} uV", flush=True)
finally:
    for c, w in (("vout 0", .5), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
if len(A) > 4:
    n = len(P); mx = sum(p[0] for p in P) / n; my = sum(p[1] for p in P) / n; g = sum((x - mx) * (y - my) for x, y in P) / sum((x - mx) ** 2 for x, _ in P); o = my - g * mx
    ppm = round((g - 1) * 1e6); po = round((my - (1 + ppm * 1e-6) * mx) / 8); R = [(x, y - x * (1 + ppm * 1e-6) - po * 8) for x, y in P]; K = 1 << 18
    T = []
    for k in range(64):   # distance-weighted mean around each table point
        q = [(max(0, 1 - abs(x - k * K) / K), e) for x, e in R]; w = sum(a for a, _ in q); T.append(round(sum(a * e for a, e in q) / w) if w > .3 else None)
    f = [t for t in T if t is not None]; i0 = T.index(f[0]); T = [T[i] if T[i] is not None else (f[0] if i < i0 else f[-1]) for i in range(64)]
    e = [y - (x * (1 + ppm * 1e-6) + po * 8 + T[int(x) >> 18] + (T[min(63, (int(x) >> 18) + 1)] - T[int(x) >> 18]) * (x % K) / K) for x, y in P]
    print(f"line {ppm} ppm {po}, table {T}\nleft over: rms {(sum(v*v for v in e)/n)**.5:.0f}, worst {min(e):.0f} {max(e):.0f} uV", flush=True)
    for k, v in enumerate(T): sure(f"cal at {k} {v}", f"at {k} = {v}\r")
    sure(f"cal at on {ppm} {po}", f"at on crc {zlib.crc32(struct.pack('<64h', *T)):08X}"); print(one(cmd("cal save", 2, "at saved")), one(cmd("cal show", .5, None))[-60:], flush=True)
