# Output ripple and noise (S10 add-on, owner 12-15). Scope CH1, AC coupled, 20 MHz BW limit, auto-scaled by scope_meas.py.
# Fixture at the posts for both runs: 10 uF electrolytic + 100 nF ceramic across OUT+ / OUT-.
# Run:  python -u ripple.py            standard probe on x1, spring tip across the fixture caps
#       python -u ripple.py coax       50 R coax from the fixture (50 R termination, DC block)
#       python -u ripple.py only=15.2  one voltage only
#       python -u ripple.py base       baseline, load unplugged (0 A only); then ripple_sub.py base.txt load.txt
# Each point: set V, KP184 CR load on, capture at 2 us/div (switching) and, at 15.2 V, 500 us/div (low frequency).
# One line per capture, PNG per capture. Load off after every point; output left at 15 V, load off.
import sys, time, subprocess
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
KP = "kunkin_kp184"
SETTLE_V = 6.0  # s after each voltage change
SETTLE_A = 3.0  # s after the load turns on
COAX = "coax" in sys.argv[1:]
ONLY = next((float(a[5:]) for a in sys.argv[1:] if a.startswith("only=")), None)
VOLTS = [1, 3, 5, 8, 10, 12, 15, 15.2] if ONLY is None else [ONLY]
BASE = "base" in sys.argv[1:]  # baseline: load unplugged, no-load points only
AMPS = [0] if BASE else [0, 0.5, 1.5, 2.9]
# volts=a,b  amps=a,b  tb=<s/div>: a quick subset at one timebase (owner 12-15: 5 ms/div covers down to 20 Hz)
_arg = lambda k: next((x[len(k) + 1:] for x in sys.argv[1:] if x.startswith(k + "=")), None)
if _arg("volts"): VOLTS = [float(x) for x in _arg("volts").split(",")]
if _arg("amps"): AMPS = [float(x) for x in _arg("amps").split(",")]
TB = float(_arg("tb")) if _arg("tb") else None
tag = ("coax" if COAX else "probe") + ("_base" if BASE else "")
SM = "../../../tools/scope_meas.py"
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except Exception: return float("nan")
def cap(name, tb):
    r = subprocess.run([sys.executable, "-u", SM, name, str(tb), "ac", "bw20", "x1"],
                       capture_output=True, text=True, timeout=90)
    line = next((l for l in r.stdout.splitlines() if l.startswith("CH1")), (r.stdout + r.stderr).strip()[-160:])
    return line
lab("set", KP, "load_on", "false"); lab("set", KP, "mode", "CR"); cmd("sense 0", 0.3)
cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 3000"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8); cmd("range high", 0.5)
print(f"ripple run, {tag}; V  I_set  keithley  scope", flush=True)
try:
    for v in VOLTS:
        cmd(f"vout {v:.3f}", 0.8)
        time.sleep(SETTLE_V)  # scope AC coupling settles after a multi-volt step (owner 12-15)
        for a in AMPS:
            amax = {1: 1.0, 3: 2.0}.get(v)  # owner 12-15: 6 W LDO guard at 1-3 V: 1 V at 1 A max, 3 V at 2 A max
            if amax is not None and a > amax:
                if a > 1.5 and amax < 1.5: continue  # 1 V: 1.5 / 2.9 A points become one 1 A point
                a = amax
            if a:
                lab("set", KP, "cr_set", f"{v/a:.3f}"); lab("set", KP, "load_on", "true")
            time.sleep(SETTLE_A if a else 1.0)
            kv = kf()
            tbs = [TB] if TB else [2e-6] + ([5e-4] if BASE or (v >= 15.2 and a in (0, 2.9)) else [])
            for tb in tbs:
                name = f"rip_{tag}_{v:g}V_{a:g}A_{tb*1e6:g}us.png"
                print(f"{v:5.2f} V  {a:3.1f} A  {kv:.4f} V  {tb*1e6:g} us/div  {cap(name, tb)}  {name}", flush=True)
            lab("set", KP, "load_on", "false"); time.sleep(0.5)
finally:
    lab("set", KP, "load_on", "false"); cmd("vout 15", 0.8); cmd("faults", 0.5)
