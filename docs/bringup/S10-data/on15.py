# Output on at 15 V, range high, 3 A limit, no load. Left on for the owner.
import time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 3000"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
cmd("range high", 0.5); cmd("vout 15", 1.2); time.sleep(1.0)
print("keithley", kth(), flush=True); cmd("faults", 0.5)
