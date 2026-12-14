# F27: does the KP184 report its current? 10 V out, limit 100 mA, load CC 10 then 50 mA.
import time, importlib.util, sys
sys.argv = ["x"]
src = open(__file__.replace("loadread.py", "ramptest.py"), encoding="utf-8").read().split("try:")[0]
exec(src)
try:
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("range high"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("vout 10", 0.8); time.sleep(0.5)
    print("load CC:", lab("set", "kunkin_kp184", "mode", "CC"), flush=True)
    for ma in ("0.010", "0.050"):
        print("set", ma, "A:", lab("set", "kunkin_kp184", "cc_set", ma), " on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
        time.sleep(1.5)
        for k in ("i_meas", "bulk_i", "v_meas", "bulk_v", "load_state"):
            print(f"  {ma} A  {k}: {lab('get', 'kunkin_kp184', k)}", flush=True)
        print(f"  {ma} A  keithley: {kth()}", flush=True)
    cmd("faults", 0.5)
finally:
    off(); time.sleep(0.5); print("after off: keithley", kth(), flush=True)
