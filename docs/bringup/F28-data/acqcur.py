# F28 stream current vs the KP184 (CC mode): 10 V out, 1.5 A limit, range auto, acq running.
# KP184 reads are only valid from about 50 mA (F27 27.28), so this covers the high range.
import time
exec(open(__file__.replace("F28-data\\acqcur.py", "F27-data\\ramptest.py").replace("F28-data/acqcur.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])

def stats(label):
    out = cmd("acq stats", 0.6)
    keep = [l.strip() for l in out.split("\n") if "I mean" in l or "OUT+ mean" in l or l.strip().startswith("IN")]
    print(f"{label}: board " + " | ".join(keep), flush=True)

try:
    print("keithley before:", kth(), flush=True)
    lab("set", "kunkin_kp184", "load_on", "false"); print("load CC:", lab("set", "kunkin_kp184", "mode", "CC"), flush=True)
    cmd("clear", 0.3)
    cmd("en lmr 1", 0.8); cmd("iset ma 1500"); cmd("range auto"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("vout 10", 1.0); time.sleep(0.5)
    cmd("acq start", 0.8); time.sleep(1.0)
    stats("no load")
    for ma in (50, 100, 200, 500, 1000):
        lab("set", "kunkin_kp184", "cc_set", f"{ma / 1000:.3f}"); lab("set", "kunkin_kp184", "load_on", "true")
        time.sleep(1.5)
        cmd("acq stats", 0.6)   # resets the window after the step
        time.sleep(1.0)
        print(f"--- {ma} mA: KP I {lab('get','kunkin_kp184','i_meas')} A  KP V {lab('get','kunkin_kp184','v_meas')} V", flush=True)
        stats(f"{ma} mA")
        f = cmd("faults", 0.5)
        lab("set", "kunkin_kp184", "load_on", "false"); time.sleep(0.5)
        if "ilim_trip" in f.split("counts")[0] or "supply_drop" in f.split("counts")[0]:
            print(f"{ma} mA: TRIP, stop", flush=True)
            break
    cmd("acq status", 0.6)
finally:
    lab("set", "kunkin_kp184", "load_on", "false")
    cmd("acq stop", 0.5)
    off(); time.sleep(0.5); print("after off: keithley", kth(), flush=True)
