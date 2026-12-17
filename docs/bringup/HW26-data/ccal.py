# MID, HIGH current and the current limit against the Keithley in series. KP184 in CV, the board's own limit sets the current. Writes nothing to the board.
#   ccal.py OUT.csv [KPV] [mA ...]
import re, sys
H = __file__.replace("\\", "/").rsplit("/", 1)[0]; src = open(H + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
KP = lambda i, v: lab("set", "kunkin_kp184", i, str(v), "--confirmed"); VK = float(A[2]) if len(A) > 2 else 4.5
L_ = [float(x) for x in A[3:]] or [1, 2, 5, 10, 20, 30, 40, 50, 100, 200, 500, 1000, 1500, 2000, 2500, 2800]
assert max(L_) <= 2800
def raw(g):
    r = cmd(f"cal step {g} 1", 3, "raw"); t = time.perf_counter()
    while not (m := re.search(r"raw (-?\d+) [nu]A", r)):
        r += s.read(400).decode("utf-8", "replace")
        if time.perf_counter() - t > 3: raise SystemExit("no capture: " + r)
        if time.perf_counter() - t > 1: s.write(b"\r"); time.sleep(.05)
    return int(m[1]) * (1000 if g == "high" else 1)
Z = {g: [] for g in ("mid", "high")}
def zeros():
    r = cmd("cal show zl", 2, None)
    for a, v, l, m, h in re.findall(r"(\d+) +(\d+\.\d\d) +(-?\d+) +(-?\d+) +(-?\d+)\r", r): Z["mid"].append((float(v), int(m))); Z["high"].append((float(v), int(h)))
    if len(Z["mid"]) != 43: raise SystemExit(f"zero table not read whole: {len(Z['mid'])}")
def zero(g, v):
    for (a, p), (b, q) in zip(Z[g], Z[g][1:]):
        if a <= v <= b: return p + (q - p) * (v - a) / (b - a)
def outv():
    m = re.search(r"raw (-?\d+) uV", "") ; r = one(cmd("adc 4", .3)); return r
def kr(a):   # smallest Keithley range that holds a mA (each reads to 120 %), read back
    w = next((q for q in (.01, .1, 1, 3) if a * 1.08 + 2 <= q * 1150), 3)
    for _ in range(3):
        lab("set", "keithley_2000", "range_dci", str(w)); g = float(lab("get", "keithley_2000", "range_dci"))
        if abs(g - w) < w * .2: return f"{w*1e3:g}mA"
    raise SystemExit(f"Keithley range {g}, wanted {w}")
n = 0
try:
    KP("load_on", "false"); KP("mode", "CV"); KP("cv_set", VK)
    lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "filter_dci", "false"); lab("set", "keithley_2000", "autorange_dci", "false"); lab("set", "keithley_2000", "range_dci", "3"); lab("set", "keithley_2000", "nplc_dci", "10"); time.sleep(1)
    if lab("get", "korad_ka3005ps", "output") != "true": lab("set", "korad_ka3005ps", "output", "true", "--confirmed"); time.sleep(5)
    for c in ("vout 0", "k1 0", "sense 0", "range mid", "iset ma 1"): cmd(c)
    zeros(); cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None)
    if "refused" in r: raise SystemExit(r)
    print(one(cmd("k1 1", .5, None))[:100], flush=True); print("KP on at 0 V", KP("load_on", "true"), f"{keith()*1e3:.5f} mA", flush=True)   # load first: switched on into a charged output it trips the guard
    cmd("range high"); cmd("iset ma 500"); cmd(f"vout {VK + 1.5:.2f}"); time.sleep(2.5); print(f"500 mA limit: {keith()*1e3:.4f} mA", one(cmd("faults", .4, None))[:80], flush=True)
    for a in (200, 100, 60, 40): cmd(f"iset ma {a}"); time.sleep(.3); print(f"   down to {a} mA: {keith()*1e3:.3f} mA", flush=True)
    last = 40
    for a in L_:
        g = "mid" if a <= 40 else "high"; cmd("range " + g); cmd(f"iset ma {a:g}") if a < last else None; K_ = kr(a); 
        while last + 50 < a: last += 50; cmd(f"iset ma {last:g}", .06, None)   # a big step up overshoots and trips the guard
        cmd(f"iset ma {a:g}"); last = a; time.sleep(1.6)
        ks = [float(lab("get", "keithley_2000", "fetch"))]; q = []
        for _ in range(10 if g == "high" else 5): q.append(raw(g)); time.sleep(.1 if g == "high" else .25); ks.append(float(lab("get", "keithley_2000", "fetch")))
        k1 = min(ks); k2 = max(ks); ma = one(cmd("ads", .5, None))
        for _ in range(5):
            if "busy" not in ma: break
            time.sleep(.3); ma = one(cmd("ads", .5, None))
        v = float(lab("get", "kunkin_kp184", "v_meas")); m = re.search(r"OUT\+? *(\d+\.\d+) V", ma); vo = float(m[1]) if m else v
        t = sum(ks) / len(ks) * 1e9; x = sum(q) / len(q); z = zero(g, vo)
        print(f"set {a:6g} mA  {g:4}  K {K_:6} true {t/1e6:10.4f} (moved {(k2-k1)*1e3:+.4f})  raw {x/1e6:10.4f}  zero {z/1e6:+8.4f}  reads {(x-z)/1e6:10.4f}  error {(x-z-t)/1e6:+8.4f} mA  limit error {t/1e6-a:+8.4f} mA  OUT {vo:.3f} V KP {v:.3f}  spread {(max(q)-min(q))/1e6:.3f}", flush=True)
        if n == 0: print("   ads:", ma[:160], flush=True)
        open(A[1], "a" if n else "w").write(f"{a},{g},{t:.0f},{x:.0f},{z:.0f},{vo}\n"); n += 1
        if t < a * 1e6 * .5: raise SystemExit("current far under the limit")
finally:
    print("KP off", KP("load_on", "false"), flush=True)
    for c, w in (("faults", .4), ("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): r = one(cmd(c, w, None)); print(r[:170] if c == "faults" else "", end="", flush=True)
    KP("mode", "CC"); KP("cc_set", .1); print(flush=True)
