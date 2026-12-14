# F28: stream current vs Keithley in series with the 100 k pot (OUT+ -> AMPS, LO -> pot -> OUT-).
# 5 V, limit 12 mA (pot under ~60 mW at the bottom of the track). One line per second while the owner turns the pot.
import time
exec(open(__file__.replace("F28-data\\potsweep.py", "F27-data\\ramptest.py").replace("F28-data/potsweep.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
SECONDS = 240
try:
    lab("set", "kunkin_kp184", "load_on", "false")
    lab("set", "keithley_2000", "function", "CURR:DC", "--confirmed"); lab("set", "keithley_2000", "autorange_dci", "false", "--confirmed")
    lab("set", "keithley_2000", "range_dci", "0.1", "--confirmed")
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 12"); cmd("range auto"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("vout 5", 1.0); cmd("acq start", 0.8)
    print("GO: set a pot position and hold it; a POINT is taken once it settles", flush=True)
    def kread():
        try: return float(lab("get", "keithley_2000", "fetch").strip('"'))
        except ValueError: return float("nan")
    def steady(v):   # last 5 reads (about 1.5 s) within 0.3 % or 0.3 uA
        return len(v) >= 5 and max(v[-5:]) - min(v[-5:]) <= max(0.003 * abs(v[-1]), 0.3e-6)
    t0 = time.time(); hist = []; last = None; npt = 0
    while time.time() - t0 < SECONDS:
        k = kread(); hist.append(k); time.sleep(0.2)
        moved = last is None or abs(k - last) > max(0.02 * abs(last), 2e-6)
        print(f"T {time.time() - t0:5.1f} s  Keithley {k * 1000:9.4f} mA{'  settled' if steady(hist) else ''}", flush=True)
        if moved and steady(hist):
            cmd("acq stats", 0.4); time.sleep(1.0)
            ks = [kread() for _ in range(3)]; km = sum(ks) / 3
            lines = [l.strip() for l in cmd("acq stats", 0.4).split("\n")]
            cur = [(lines[i - 1].split()[0], lines[i - 1].split()[3], l.split("min")[0].replace("I mean", "").strip())
                   for i, l in enumerate(lines) if l.startswith("I mean") and i > 0]
            drift = (max(ks) - min(ks)) * 1000
            npt += 1; last = km; hist = []
            print(f"POINT {npt}: Keithley {km * 1000:.4f} mA (spread {drift:.4f} mA) | board " +
                  " ; ".join(f"{c[0]} n={c[1]} {c[2]}" for c in cur), flush=True)
    cmd("faults", 0.5)
finally:
    cmd("acq stop", 0.5); off(); time.sleep(0.5)
    print("after off: keithley", lab("get", "keithley_2000", "fetch"), flush=True)
