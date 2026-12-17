# After a solder job: supply current, boot, then 1 to 10 V with no load on the Keithley. Stops at the first bad value.
import sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
KO = lambda i: float(lab("get", "korad_ka3005ps", i)); good = False
try:
    lab("set", "kunkin_kp184", "load_on", "false", "--confirmed"); lab("set", "keithley_2000", "function", "DCV")
    lab("set", "korad_ka3005ps", "output", "true", "--confirmed")
    for _ in range(5):
        v, i = KO("vout"), KO("iout"); print(f"KORAD {v:.2f} V {i:.3f} A", flush=True)
        if i > 1.0: raise SystemExit("board supply current too high")
        time.sleep(1)
    r = one(cmd("faults", .5, None)); print("faults", r[:200], flush=True)
    if not r.strip(): raise SystemExit("board silent")
    for c in ("vout 0", "k1 0", "sense 0", "range high", "iset ma 100"): cmd(c)
    print(one(cmd("en lmr 1", .7, None))[:120], flush=True); r = one(cmd("en cos 1", 1, None)); print(r[:260], flush=True); cmd("acq start", .5, None)
    if "refused" in r or "TRIP" in r: raise SystemExit("LDO did not start")
    print(one(cmd("k1 1", .5, None))[:120], flush=True)
    for u in (1, 3.3, 5, 10):
        cmd(f"vout {u}"); time.sleep(1.8); v = float(lab("get", "keithley_2000", "fetch")); print(f"asked {u} V: Keithley {v:.5f} V", flush=True)
        if abs(v - u) > .05: raise SystemExit("voltage wrong")
    r = one(cmd("faults", .5, None)); print("faults", r[:200], flush=True); good = True
finally:
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    if not good: print("KORAD off", lab("set", "korad_ka3005ps", "output", "false", "--confirmed"), flush=True)
print("NOLOAD OK", flush=True)
