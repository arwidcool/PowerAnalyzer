# 10.6 at the new max: vout 15.5 V, remote sense on, no load / 2.7 A / 3 A (KP184 CR). Output left on at 15.5 V, load off.
import time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except Exception as e: return float("nan")
KP = "kunkin_kp184"
print("KP off:", lab("set", KP, "load_on", "false"), flush=True)
cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 3000"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
cmd("range high", 0.5); cmd("vout 15.5", 1.5); time.sleep(1.0)
cmd("sense 1", 0.5); time.sleep(3.0)
cmd("faults", 0.5); cmd("sense", 0.5); cmd("vset", 0.5)
print(f"15.5 V no load: keithley {kf():.4f} V", flush=True)
for r, tag in (("5.74", "2.7 A"), ("5.17", "3 A")):
    lab("set", KP, "mode", "CR"); lab("set", KP, "cr_set", r)
    print(f"KP CR {r} R on ({tag}):", lab("set", KP, "load_on", "true"), flush=True)
    time.sleep(3.0)
    print(f"  loaded: keithley {kf():.4f} V  KP {lab('get', KP, 'i_meas')} A", flush=True)
    cmd("sense", 0.5); cmd("vset", 0.5)
    print("  KP off:", lab("set", KP, "load_on", "false"), flush=True)
    time.sleep(1.5)
    print(f"  after: keithley {kf():.4f} V", flush=True)
cmd("faults", 0.5)
