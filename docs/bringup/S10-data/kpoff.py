import time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
time.sleep(0.8)
print("keithley", kth(), flush=True)
cmd("faults", 0.5)
