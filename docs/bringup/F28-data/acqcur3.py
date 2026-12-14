# F28 stream current vs the Keithley 2000 in series (OUT+ -> AMPS, LO -> KP184 +). 10 V, limit 1.5 A, range auto.
# Per point: KP off, Keithley range set, KP on, settle, stream window, Keithley mean of 3 reads.
import time
exec(open(__file__.replace("F28-data\\acqcur3.py", "F27-data\\ramptest.py").replace("F28-data/acqcur3.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def krange(r):
    lab("set", "keithley_2000", "range_dci", r, "--confirmed")
def kmean():
    v = []
    for _ in range(3):
        try: v.append(float(lab("get", "keithley_2000", "fetch").strip('"')))
        except ValueError: pass
        time.sleep(0.3)
    return sum(v) / len(v) if v else float("nan")
def point(label, rng, ma):
    lab("set", "kunkin_kp184", "load_on", "false"); time.sleep(0.3)
    krange(rng)
    if ma:
        lab("set", "kunkin_kp184", "cc_set", f"{ma / 1000:.3f}"); lab("set", "kunkin_kp184", "load_on", "true")
    time.sleep(1.5)
    cmd("acq stats", 0.6); time.sleep(1.0)
    k = kmean()
    out = cmd("acq stats", 0.6)
    lines = [l.strip() for l in out.split("\n")]
    cur = [(lines[i - 1].split()[0], l) for i, l in enumerate(lines) if l.startswith("I mean") and i > 0]
    print(f"POINT {label}: Keithley {k * 1000:.4f} mA (range {rng} A) | board " +
          " ; ".join(f"{ch} {l}" for ch, l in cur), flush=True)
    f = cmd("faults", 0.5)
    if "ilim_trip" in f.split("counts")[0] or "supply_drop" in f.split("counts")[0]:
        raise SystemExit(f"{label}: TRIP")
try:
    lab("set", "kunkin_kp184", "load_on", "false"); lab("set", "kunkin_kp184", "mode", "CC")
    lab("set", "keithley_2000", "function", "CURR:DC", "--confirmed"); lab("set", "keithley_2000", "autorange_dci", "false", "--confirmed")
    krange("0.01")
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 1500"); cmd("range auto"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("vout 10", 1.0); time.sleep(0.5)
    cmd("acq start", 0.8); time.sleep(0.5)
    point("KP off (leakage)", "0.01", 0)
    for ma in (20, 25, 45):
        point(f"KP {ma} mA", "0.1", ma)
    point("KP 200 mA", "1", 200)
    point("KP 1000 mA", "3", 1000)
    cmd("acq status", 0.6)
finally:
    lab("set", "kunkin_kp184", "load_on", "false")
    cmd("acq stop", 0.5)
    off(); time.sleep(0.5); krange("3"); print("after off: keithley", lab("get", "keithley_2000", "fetch"), flush=True)
