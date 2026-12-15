# Where does the output start to sag at ~2.9 A? vout 15.0..15.5 V, sense off, KP184 CR = V / 2.9 A, 2 s per step.
import time
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except Exception: return float("nan")
KP = "kunkin_kp184"
lab("set", KP, "load_on", "false"); cmd("sense 0", 0.5)
lab("set", KP, "mode", "CR")
print("set_V  noload_V  load_V  I_A  sag_mV", flush=True)
for mv in range(15000, 15501, 50):
    v = mv / 1000
    cmd(f"vout {v:.3f}", 0.8); time.sleep(0.8)
    nl = kf()
    lab("set", KP, "cr_set", f"{v/2.9:.3f}"); lab("set", KP, "load_on", "true"); time.sleep(2.0)
    ld = kf(); i = lab("get", KP, "i_meas")
    lab("set", KP, "load_on", "false"); time.sleep(0.8)
    print(f"{v:.3f}  {nl:.4f}  {ld:.4f}  {i}  {(nl-ld)*1000:.0f}", flush=True)
cmd("vout 15", 1.0); cmd("faults", 0.5)
