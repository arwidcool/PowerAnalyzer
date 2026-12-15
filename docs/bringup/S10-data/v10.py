import time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
cmd("vout 10", 1.2); time.sleep(1.0)
print("keithley", kth(), flush=True); cmd("faults", 0.5)
