# As curcal.py, but per voltage the relay opens for a fresh resistance and a live zero, so a drifting resistor does not matter.
#   curcal2.py low OUT.csv V V V ...
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
RNG = A[1]; W = {"low": 1, "mid": 1, "high": 1000}[RNG]
zt = [l.split() for l in open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/zerocal.txt", encoding="utf-8") if re.match(r" ?\d+ +[\d.]+ V ", l)]
Z = [(float(r[1]), float(r[r.index(RNG) + 1])) for r in zt]
def zero(v):
    for (a, p), (b, q) in zip(Z, Z[1:]):
        if a <= v <= b: return p + (q - p) * (v - a) / (b - a)
def ohms():
    lab("set", "keithley_2000", "function", "OHM2W"); time.sleep(1.5); v = [float(lab("get", "keithley_2000", "fetch")) for _ in range(8)]; return sum(v) / 8, max(v) - min(v)
def raw():
    r = cmd(f"cal step {RNG} 1", 3, "raw"); t = time.perf_counter()
    while not (m := re.search(r"raw (-?\d+) [nu]A", r)):
        r += s.read(400).decode("utf-8", "replace")
        if time.perf_counter() - t > 3: raise SystemExit("no capture: " + r)
        if time.perf_counter() - t > 1: s.write(b"\r"); time.sleep(.05)
    return int(m[1]) * W
P = []; R0 = ohms(); print(f"R before {R0[0]:.2f} ohm, spread {R0[1]:.2f}", flush=True)
lab("set", "keithley_2000", "function", "DCV"); time.sleep(.5)
if lab("get", "korad_ka3005ps", "output") != "true": lab("set", "korad_ka3005ps", "output", "true", "--confirmed"); time.sleep(4)
try:
    for c in ("vout 0", "k1 0", "sense 0", "range " + RNG, "iset ma 20"): cmd(c)
    cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None); cmd("range " + RNG, .3, None); print(one(cmd("k1 1", .5, None))[:140], flush=True)
    if "refused" in r: raise SystemExit(r)
    for v in map(float, A[3:]):
        cmd("k1 0", .3, None); setv(v); time.sleep(1); ra, sp = ohms(); z1 = sum(raw() for _ in range(4)) / 4; lab("set", "keithley_2000", "function", "DCV")
        cmd("k1 1", .5, None); time.sleep(1.5); k1 = keith(); q = [raw() for _ in range(5)]; k = (k1 + keith()) / 2
        cmd("k1 0", .5, None); time.sleep(.6); z2 = sum(raw() for _ in range(4)) / 4; rb, sp2 = ohms()
        if abs(k - v) > .02: raise SystemExit(f"output {k} V, asked {v}")
        R = (ra + rb) / 2; i = k / R * 1e9; m = sum(q) / 5 - (z1 + z2) / 2; P.append((v, k, R, i, m)); print(f"{v:5.2f} V  R {ra:.1f} {rb:.1f}  true {i/1e3:8.3f}  zero {z1/1e3:7.3f} {z2/1e3:7.3f} (table {zero(k)/1e3:7.3f})  reads {m/1e3:8.3f}  error {(m-i)/1e3:+7.3f} uA = {(m/i-1)*100:+.3f} %", flush=True)
        open(A[2], "a" if len(P) > 1 else "w").write(",".join(f"{x:.6f}" for x in P[-1]) + "\n")
finally:
    for c, w in (("faults", .4), ("vout 0", .5), ("k1 0", .3), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): r = one(cmd(c, w, None)); print(r[:160] if c == "faults" else "", end="", flush=True)
    time.sleep(1); R1 = ohms(); print(f"\nR after {R1[0]:.2f} ohm, spread {R1[1]:.2f}", flush=True); lab("set", "keithley_2000", "function", "DCV")
