import time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
print("KP on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
time.sleep(0.8)
print("keithley", kth(), "| KP", lab("get", "kunkin_kp184", "i_meas"), "A", flush=True)
cmd("faults", 0.5)
