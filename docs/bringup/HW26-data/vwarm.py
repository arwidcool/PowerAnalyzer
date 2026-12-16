# What drifts as the board warms: Keithley against LDO_VOLT, SENSE_DIV, OUT_DIV (averaged captures) and VREF at 5 and 14 V.
#   vwarm.py OFF_SECONDS ON_SECONDS
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
def raw(w):
    r = cmd(f"cal step {w} 1", 4, "uV"); t = time.perf_counter()
    while not re.search(r"raw [\d.]+ V", r):
        r += s.read(400).decode("utf-8", "replace")
        if time.perf_counter() - t > 4: return 0.
    return float(re.search(r"raw ([\d.]+)", r)[1]) * 1e3
try:
    if float(A[1]):
        lab("set", "korad_ka3005ps", "output", "false", "--confirmed"); print("off", A[1], "s", flush=True); time.sleep(float(A[1]))
        lab("set", "korad_ka3005ps", "output", "true", "--confirmed")
    t0 = time.time(); time.sleep(3)
    for c in ("vout 0", "k1 0", "sense 0", "range high", "iset ma 100"): cmd(c)
    cmd("en lmr 1", .7, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); cmd("k1 1", .5, None)
    while time.time() - t0 < float(A[2]):
        for c in (21210, 58910):
            cmd(f"vset raw {c}"); time.sleep(.8); k = keith(); l = raw("ldo"); a, b = raw("ads0"), raw("ads1"); r = one(cmd("ads", .6, None)); i = r.find("VREF ")
            print(f"{time.time() - t0:6.1f} {c} keith {k * 1000:.3f} ldo {l:.3f} ads0 {a:.4f} ads1 {b:.4f} {r[i:i + 14]}", flush=True)
finally:
    for c, w in (("vout 0", .5), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    print("DONE", flush=True)
