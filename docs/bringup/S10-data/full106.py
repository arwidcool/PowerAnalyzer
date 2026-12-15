import time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except Exception as e: return f"err {e}"
KP = "kunkin_kp184"
print("KP off:", lab("set", KP, "load_on", "false"), flush=True)
cmd("vout 15", 1.5); time.sleep(1.0)
cmd("vset raw 65535", 1.0); time.sleep(1.0)
cmd("faults", 0.5)
print(f"full code no load: keithley {kf():.4f} V", flush=True)
for r, tag in (("5.77", "2.7 A"), ("5.19", "3 A")):
    lab("set", KP, "mode", "CR"); lab("set", KP, "cr_set", r)
    print(f"KP CR {r} R on ({tag}):", lab("set", KP, "load_on", "true"), flush=True)
    time.sleep(1.5)
    print(f"  loaded: keithley {kf():.4f} V  KP {lab('get', KP, 'i_meas')} A", flush=True)
    print("  KP off:", lab("set", KP, "load_on", "false"), flush=True)
    time.sleep(1.0)
    print(f"  after: keithley {kf():.4f} V", flush=True)
cmd("vout 15", 1.0); time.sleep(0.5)
print(f"back to vout 15: keithley {kf():.4f} V", flush=True)
cmd("faults", 0.5)
