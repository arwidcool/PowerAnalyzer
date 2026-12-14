# F27 current limit, S9 9.4e method: KP184 in CV below the setpoint (never CR: it fights the CC loop, S9 9.4).
# 10 V set; the load holds 8 V then 5 V, so the source must sit at its limit. Guard (fold) on.
import time
exec(open(__file__.replace("cctest-cv.py", "ramptest.py"), encoding="utf-8").read().split("try:")[0])
def rd(label):
    for i in range(3):
        time.sleep(0.7)
        print(f"{label} #{i}: keithley {kth()}  load V {lab('get','kunkin_kp184','v_meas')}  load I {lab('get','kunkin_kp184','i_meas')}", flush=True)
    f = cmd("faults", 0.5)
    if "ilim_trip" in f.split("counts")[0]:
        print(f"{label}: TRIP", flush=True)
        lab("set", "kunkin_kp184", "load_on", "false"); cmd("clear", 0.3); cmd("vout 0", 0.3); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
        return False
    return True
try:
    print("keithley before:", kth(), flush=True)
    lab("set", "kunkin_kp184", "load_on", "false"); print("load CV:", lab("set", "kunkin_kp184", "mode", "CV"), flush=True)
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("range high"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    for ma in (100, 50, 20):
        print(f"--- limit {ma} mA", flush=True)
        cmd(f"iset ma {ma}"); cmd("vout 10", 0.8); time.sleep(0.3)
        lab("set", "kunkin_kp184", "cv_set", "8"); lab("set", "kunkin_kp184", "load_on", "true")
        if rd(f"{ma} mA, load holds 8 V"):
            lab("set", "kunkin_kp184", "cv_set", "5"); rd(f"{ma} mA, load holds 5 V")
        lab("set", "kunkin_kp184", "load_on", "false"); time.sleep(0.5)
        print(f"{ma} mA, load off: keithley {kth()}", flush=True)
        cmd("vout 0", 0.5)
    cmd("range", 0.5); cmd("fold", 0.5); cmd("faults", 0.5)
finally:
    off(); time.sleep(0.5); print("after off: keithley", kth(), flush=True)
