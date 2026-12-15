# S10.1 / 10.2: load step 0 -> ~2.9 A (KP184 CR 5.1 R) at VOUT, range high, limit 3 A.
# Bench: Keithley DCV on the posts, KP184 CR across the posts, scope CH1 on + (ground clip on -).
# Usage: python -u s10_1.py <vout> <tag>
import sys, time, subprocess
exec(open(__file__.replace("S10-data\\s10_1.py", "F27-data\\ramptest.py").replace("S10-data/s10_1.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
V = sys.argv[1] if len(sys.argv) > 1 else "15"
TAG = sys.argv[2] if len(sys.argv) > 2 else "s10_1"
TB = sys.argv[3] if len(sys.argv) > 3 else "0.0001"
TRIG = sys.argv[4] if len(sys.argv) > 4 else "-0.04"
LO = sys.argv[5] if len(sys.argv) > 5 else "-0.3"
TC = sys.argv[6] if len(sys.argv) > 6 else "HFR"
D = __file__.replace("\\", "/").rsplit("/", 1)[0]
SCOPE = D + "/../../../tools/scope_meas.py"
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
try:
    print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
    print("KP CR:", lab("set", "kunkin_kp184", "mode", "CR"), lab("set", "kunkin_kp184", "cr_set", "5.1"), flush=True)
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 3000"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("range high", 0.5); cmd(f"vout {V}", 1.2); time.sleep(1.0)
    print(f"no load: keithley {kf():.4f} V", flush=True)
    cmd("faults", 0.5)
    sc = subprocess.Popen([sys.executable, "-u", SCOPE, f"{D}/{TAG}.png", TB, V, f"lo={LO}",
                           f"single={TRIG}", "wait=15", f"tc={TC}"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for ln in sc.stdout:
        print("scope:", ln.rstrip(), flush=True)
        if ln.startswith("armed"):
            break
    t = time.time()
    print("KP on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
    time.sleep(0.8)
    print(f"loaded: keithley {kf():.4f} V  KP {lab('get','kunkin_kp184','v_meas')} V {lab('get','kunkin_kp184','i_meas')} A"
          f"  ({time.time() - t:.1f} s on)", flush=True)
    print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
    for ln in sc.stdout:
        print("scope:", ln.rstrip(), flush=True)
    sc.wait()
    time.sleep(0.5)
    print(f"after: keithley {kf():.4f} V", flush=True)
    cmd("faults", 0.5)
finally:
    off()
