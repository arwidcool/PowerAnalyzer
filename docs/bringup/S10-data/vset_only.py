# set the output to argv[1] V, KP off, print the Keithley
import sys, time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
cmd(f"vout {float(sys.argv[1]):.3f}", 0.8); time.sleep(1.0)
print("keithley", lab("get", "keithley_2000", "fetch_fresh"), flush=True)
