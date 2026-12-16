# audit build: pump low point during range changes, ramps at a 20 mA limit (no guard trip), 1 A load on a 100 mA limit, LOW noise
import re, sys, time
sys.argv = ["rangeload.py", "1", "1000", "5"]
H = "G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/docs/bringup/HW26-data/rangeload.py"
src = open(H, encoding="utf-8").read().split("\ntry:")[0].replace("__file__", repr(H)); exec(src)
one = lambda c, w=.4, n=330: print(f"[{c}]", " ".join(cmd(c, w, None).split())[:n], flush=True)
try:
    kp("load_on", "false"); kp("mode", "CC")
    for c in ("clear", "vout 0", "range auto", "iset ma 1000"): cmd(c)
    cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); one("acq"); one("acq noise 1000", 1.6); one("pump")
    cmd("vout 5", 1.0, None); one("pump"); time.sleep(2.5); one("acq noise 1000", 1.6)
    cmd("k1 1", .6, None); kp("cc_set", "1.0")
    for k in range(10): kp("load_on", "true"); time.sleep(.15); kp("load_on", "false"); time.sleep(.15)
    one("pump"); one("range extend"); one("supply"); one("rails")
    for v in (15, 5, 15, 3): cmd(f"vout {v}", .5, None)
    one("pump"); cmd("vout 0", .6, None)
    print("ramps, 20 mA limit", flush=True); cmd("iset ma 20")
    for k in range(6): cmd("vout 10", .6, None); r = " ".join(cmd("ovp", .3, None).split())[:150]; cmd("vout 0", .5, None); print(k, r, flush=True)
    one("fold"); one("faults")
    print("1 A load on a 100 mA limit", flush=True); cmd("iset ma 100"); cmd("vout 5", .6, None)
    for k in range(4):
        kp("load_on", "true"); time.sleep(.3); r = " ".join(cmd("ovp", .3, None).split())[:130]; kp("load_on", "false"); time.sleep(.3); print(k, r, "|", " ".join(cmd("fold", .3, None).split())[:130], flush=True)
    one("faults"); one("acq stats", .6, 600)
finally:
    print("load off:", kp("load_on", "false"), flush=True)
    for c, w in (("vout 0", .6), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .2), ("en lmr 0", .2), ("iset ma 1000", .2), ("faults", .3)): one(c, w)
