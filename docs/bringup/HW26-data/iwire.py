# Hookup 3 check: KP184 + and Keithley INPUT HI on the + post, KP184 - to Keithley AMPS, Keithley LO on the - post. 2 V, at most 0.3 A.
import sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
K = lambda i: float(lab("get", "kunkin_kp184", i)); KS = lambda i, v: lab("set", "kunkin_kp184", i, str(v), "--confirmed")
def fn(f): r = lab("set", "keithley_2000", "function", f); time.sleep(1.2); return lab("get", "keithley_2000", "function")
try:
    print("KP off", KS("load_on", "false"), "mode", KS("mode", "CC"), "set", KS("cc_set", .1), lab("get", "kunkin_kp184", "cc_set"), flush=True)
    for k, v in (("autorange_dci", "false"), ("range_dci", "3"), ("filter_dci", "false"), ("filter_dcv", "false"), ("nplc_dci", "1")): lab("set", "keithley_2000", k, v)
    print("Keithley", fn("DCV"), [f"{k}={lab('get', 'keithley_2000', k)}" for k in ("range_dci", "autorange_dci", "filter_dci", "filter_dcv")], flush=True)
    if lab("get", "korad_ka3005ps", "output") != "true": lab("set", "korad_ka3005ps", "output", "true", "--confirmed"); time.sleep(5)
    for c in ("vout 0", "k1 0", "sense 0", "range high", "iset ma 100"): cmd(c)
    cmd("en lmr 1", .7, None); r = one(cmd("en cos 1", 1, None)); cmd("acq start", .5, None)
    if "refused" in r: raise SystemExit(r)
    print(one(cmd("k1 1", .5, None))[:120], flush=True); setv(2); time.sleep(1.5)
    v = keith(); print(f"no load, 2 V asked: Keithley {v:.5f} V, KP {K('v_meas')} V", flush=True)
    if not 1.95 < v < 2.05: raise SystemExit("wiring: the Keithley does not see the output voltage")
    cmd("iset ma 500"); z = fn("DCI"); time.sleep(.5); print(z, f"zero {keith()*1e3:.4f} mA", flush=True)
    for a in (.1, .3):
        KS("cc_set", a); KS("load_on", "true"); time.sleep(1.5); i = keith(); ki = K("i_meas"); kv = K("v_meas")
        print(f"KP set {a} A: Keithley {i*1e3:.3f} mA, KP {ki*1e3:.1f} mA {kv:.3f} V", flush=True)
        if abs(i) < a * .7: raise SystemExit("the Keithley sees too little of the current")
        fn("DCV"); u = keith(); print(f"   swapped to volts under load: {u:.5f} V, KP {K('i_meas')*1e3:.1f} mA {K('v_meas'):.3f} V", flush=True)
        fn("DCI"); print(f"   back to amps: {keith()*1e3:.3f} mA", flush=True); KS("load_on", "false"); time.sleep(.5)
finally:
    print("KP off", KS("load_on", "false"), flush=True)
    for c, w in (("faults", .4), ("vout 0", .5), ("k1 0", .3), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): r = one(cmd(c, w, None)); print(r[:150] if c == "faults" else "", end="", flush=True)
    print(flush=True)
