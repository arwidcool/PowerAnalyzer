# Load on (KP184 CR 5.1 R) with the output already at 15 V; scope untouched. Then load off, output off.
import time, subprocess
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
SC = ["python", "-u", "../../../tools/scope_meas.py", "state"]
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
try:
    print(f"before: keithley {kf():.4f} V", flush=True)
    print("KP on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
    time.sleep(0.8)
    print(f"loaded: keithley {kf():.4f} V  KP {lab('get','kunkin_kp184','i_meas')} A", flush=True)
    r = subprocess.run(SC + ["s10_1_load.png"], capture_output=True, text=True, timeout=40).stdout
    print([l for l in r.splitlines() if "TRIG:STAT" in l or l.startswith("ok")], flush=True)
    print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
    time.sleep(0.5)
    print(f"after: keithley {kf():.4f} V", flush=True)
    cmd("faults", 0.5)
finally:
    off()
