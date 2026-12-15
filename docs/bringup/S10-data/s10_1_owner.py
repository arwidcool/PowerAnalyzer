# S10.1 with the owner's scope setup (DC, 1 V/div, -15 V offset, single, falling 14.95 V, 200 us/div): scope untouched.
import sys, time, subprocess
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
SC = ["python", "-u", "../../../tools/scope_meas.py", "state"]
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def trig():
    r = subprocess.run(SC, capture_output=True, text=True, timeout=30).stdout
    return next((l for l in r.splitlines() if "TRIG:STAT" in l), "?")
try:
    print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), lab("set", "kunkin_kp184", "mode", "CR"),
          lab("set", "kunkin_kp184", "cr_set", "5.1"), flush=True)
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 3000"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("range high", 0.5); cmd("vout 15", 1.2); time.sleep(1.0)
    print(f"no load: keithley {kf():.4f} V | scope {trig()}", flush=True)
    t = time.time()
    print("KP on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
    time.sleep(0.8)
    print(f"loaded: keithley {kf():.4f} V  KP {lab('get','kunkin_kp184','i_meas')} A ({time.time()-t:.1f} s) | scope {trig()}", flush=True)
    print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
    time.sleep(0.5)
    print(f"after: keithley {kf():.4f} V", flush=True)
    cmd("faults", 0.5)
finally:
    off()
r = subprocess.run(SC + ["s10_1_owner.png"], capture_output=True, text=True, timeout=40).stdout
print([l for l in r.splitlines() if "TRIG:STAT" in l or l.startswith("ok")], flush=True)
