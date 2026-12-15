# S10.2 at 5 V: KP184 CR 1.72 R (~2.9 A), scope single, HF-reject trigger. Output left on.
import sys, time, subprocess
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
TAG = sys.argv[1] if len(sys.argv) > 1 else "s10_2_5v"
TRIG = sys.argv[2] if len(sys.argv) > 2 else "4.955"
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
cmd("vout 5", 1.2); time.sleep(1.0)
print("KP CR:", lab("set", "kunkin_kp184", "mode", "CR"), lab("set", "kunkin_kp184", "cr_set", "1.72"), flush=True)
print(f"no load: keithley {kf():.4f} V", flush=True)
sc = subprocess.Popen([sys.executable, "-u", "../../../tools/scope_meas.py", f"{TAG}.png", "0.0001", "5", "lo=4.80",
                       f"single={TRIG}", "wait=15", "tc=HFR"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
for ln in sc.stdout:
    print("scope:", ln.rstrip(), flush=True)
    if ln.startswith("armed"): break
print("KP on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
time.sleep(0.8)
print(f"loaded: keithley {kf():.4f} V  KP {lab('get','kunkin_kp184','i_meas')} A", flush=True)
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
cmd("vout 5", 1.2); time.sleep(1.0)
for ln in sc.stdout: print("scope:", ln.rstrip(), flush=True)
sc.wait(); time.sleep(0.5)
print(f"after: keithley {kf():.4f} V", flush=True)
cmd("faults", 0.5)
