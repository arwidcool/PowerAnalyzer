# Quick grid: every voltage x a few loads, Keithley at the posts, KP184 CR = V / I, ~1 s per point. Streams each line.
# Load off and output back to 15 V at the end (load off on any error).
import time, sys
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except Exception: return float("nan")
KP = "kunkin_kp184"
VOLTS = [1, 3, 5, 8, 10, 12, 14, 15, 15.25, 15.5]
AMPS = [0.5, 1.5, 2.9]
lab("set", KP, "load_on", "false"); cmd("sense 0", 0.3); lab("set", KP, "mode", "CR")
print("set_V  I_set  noload_V  load_V  I_A  drop_mV", flush=True)
try:
    for v in VOLTS:
        cmd(f"vout {v:.3f}", 0.5); time.sleep(0.4)
        nl = kf()
        for a in AMPS:
            lab("set", KP, "cr_set", f"{v/a:.3f}"); lab("set", KP, "load_on", "true"); time.sleep(0.9)
            ld = kf(); i = lab("get", KP, "i_meas")
            lab("set", KP, "load_on", "false"); time.sleep(0.3)
            print(f"{v:6.3f}  {a:3.1f}  {nl:.4f}  {ld:.4f}  {i}  {(nl-ld)*1000:.0f}", flush=True)
finally:
    lab("set", KP, "load_on", "false"); cmd("vout 15", 0.8); cmd("faults", 0.5)
