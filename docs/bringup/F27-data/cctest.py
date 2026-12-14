# F27 current limit with the load: 10 V set, KP184 in CR. A load over the limit puts the source in CC.
# Per limit: under the limit (stays CV), then about 2x the limit (CC: V = I_lim x R).
import time
exec(open(__file__.replace("cctest.py", "ramptest.py"), encoding="utf-8").read().split("try:")[0])
def read(label):
    time.sleep(1.0)
    print(f"{label}: keithley {kth()}  load V {lab('get','kunkin_kp184','v_meas')}  load I {lab('get','kunkin_kp184','i_meas')}", flush=True)
    f = cmd("faults", 0.5)
    if "FOLD" in f or "ilim_trip" in f.split("counts")[0]:
        print(f"{label}: TRIP", flush=True)
        lab("set", "kunkin_kp184", "load_on", "false")
        cmd("clear", 0.3); cmd("vout 0", 0.3); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)   # re-arm for the next step
try:
    print("keithley before:", kth(), flush=True)
    lab("set", "kunkin_kp184", "load_on", "false"); print("load CR:", lab("set", "kunkin_kp184", "mode", "CR"), flush=True)
    cmd("clear", 0.3)
    cmd("en lmr 1", 0.8); cmd("range high"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    for ma, r_under, r_over in ((100, 200, 50), (50, 400, 100), (20, 1000, 250)):
        print(f"--- limit {ma} mA", flush=True)
        cmd(f"iset ma {ma}"); cmd("vout 10", 0.8); time.sleep(0.3)
        lab("set", "kunkin_kp184", "cr_set", str(r_under)); lab("set", "kunkin_kp184", "load_on", "true")
        read(f"{ma} mA, {r_under} R (expect CV 10 V, {10000 // r_under} mA)")
        lab("set", "kunkin_kp184", "cr_set", str(r_over))
        read(f"{ma} mA, {r_over} R (expect CC {ma} mA, {ma * r_over / 1000:.1f} V)")
        lab("set", "kunkin_kp184", "cr_set", str(r_under))
        read(f"{ma} mA, back to {r_under} R (expect CV 10 V)")
        lab("set", "kunkin_kp184", "load_on", "false"); cmd("vout 0", 0.5); time.sleep(0.3)
    cmd("fold", 0.5); cmd("faults", 0.5)
finally:
    off(); time.sleep(0.5); print("after off: keithley", kth(), flush=True)
