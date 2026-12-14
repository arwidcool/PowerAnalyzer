# F27: 10 V out, limit 100 mA, load CC 50 mA: Keithley vs load vs board ADS, five reads each.
import time, sys
exec(open(__file__.replace("load50.py", "ramptest.py"), encoding="utf-8").read().split("try:")[0])
try:
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("range high"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("vout 10", 0.8); time.sleep(0.5)
    print("no load: keithley", kth(), flush=True); cmd("ads", 0.8)
    lab("set", "kunkin_kp184", "mode", "CC"); lab("set", "kunkin_kp184", "cc_set", "0.050")
    print("load on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True); time.sleep(1.0)
    for i in range(5):
        print(f"50 mA #{i}: keithley {kth()}  load V {lab('get','kunkin_kp184','v_meas')}  load I {lab('get','kunkin_kp184','i_meas')}", flush=True)
    cmd("ads", 0.8); cmd("range", 0.5); cmd("faults", 0.5)
finally:
    off(); time.sleep(0.5); print("after off: keithley", kth(), flush=True)
