# S10.7 cross-check of the slow setpoint step: DC coupling (no AC-coupling droop), remote sense trim off, low output so the scope offset reaches it.
# usage: python -u vstep_dc.py <V> <dv> <tb_s> [tag] [sense 0|1]
import sys, time, subprocess
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
V, DV, TB = float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3])
TAG = sys.argv[4] if len(sys.argv) > 4 else f"vstepdc_{V:g}V_{DV*1000:g}mV_{TB*1e6:g}us"
SENSE = sys.argv[5] if len(sys.argv) > 5 else "0"
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
cmd(f"sense {SENSE}", 0.3)
cmd(f"vout {V:.3f}", 0.3); cmd("k1 1", 0.8); time.sleep(0.5)
C0 = round((0.159824 * V + 0.008501) / 2.5 * 65535); C1 = round((0.159824 * (V + DV) + 0.008501) / 2.5 * 65535)
print("codes", C0, "->", C1, flush=True)
cmd(f"vset raw {C0}", 0.3); time.sleep(2.0)
print(f"before: keithley {kf():.4f} V", flush=True)
sc = subprocess.Popen([sys.executable, "-u", "../../../tools/scope_meas.py", f"{TAG}.png", f"{TB}", f"{V}", "x1", "bw20",
                       f"lo={V + 1.3 * DV}", f"single={V + 0.5 * DV}", "rise", "wait=15"] + sys.argv[6:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
for ln in sc.stdout:
    print("scope:", ln.rstrip(), flush=True)
    if ln.startswith("armed"): time.sleep(1.0); break
t0 = time.time(); cmd(f"vset raw {C1}", 0.3)
for ln in sc.stdout: print("scope:", ln.rstrip(), flush=True)
sc.wait(); time.sleep(0.5)
print(f"after: keithley {kf():.4f} V", flush=True)
cmd(f"vout {V:.3f}", 0.3)
cmd("faults", 0.5)
