# S10.7 loop check: rising setpoint step V -> V+dv (source only: a falling step just drains the caps), scope x1 AC 20 MHz single shot, KP off.
# usage: python -u vstep.py <V> <dv> <tb_s> [tag] [extra scope_meas args, later ones win]
import sys, time, subprocess
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
V, DV, TB = float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3])
TAG = sys.argv[4] if len(sys.argv) > 4 else f"vstep_{V:g}V_{DV*1000:g}mV_{TB*1e6:g}us"
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
cmd(f"vout {V:.3f}", 0.3); cmd("k1 1", 0.8); time.sleep(0.5)
C0 = round((0.159824 * V + 0.008501) / 2.5 * 65535); C1 = round((0.159824 * (V + DV) + 0.008501) / 2.5 * 65535)
print("codes", C0, "->", C1, flush=True)
cmd(f"vset raw {C0}", 0.3)
time.sleep(6.0)  # AC coupling settles
print(f"before: keithley {kf():.4f} V", flush=True)
sc = subprocess.Popen([sys.executable, "-u", "../../../tools/scope_meas.py", f"{TAG}.png", f"{TB}", "ac", "x1", "bw20",
                       f"lo={1.2 * DV}", f"single={0.4 * DV}", "rise", "wait=15"] + sys.argv[5:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
for ln in sc.stdout:
    print("scope:", ln.rstrip(), flush=True)
    if ln.startswith("armed"): time.sleep(1.0); break
cmd(f"vset raw {C1}", 0.3)
for ln in sc.stdout: print("scope:", ln.rstrip(), flush=True)
sc.wait(); time.sleep(0.5)
print(f"after: keithley {kf():.4f} V", flush=True)
cmd(f"vout {V:.3f}", 0.3)
cmd("faults", 0.5)
