# F28: does the 983 R pot (last 1 % of a 100 k track) heat at 7 V? Cold R, 15 s at 7 V (Keithley DCV + board IN1 each ~1.5 s), off, R at once.
import time
exec(open(__file__.replace("F28-data\\potheat.py", "F27-data\\ramptest.py").replace("F28-data/potheat.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
try:
    lab("set", "keithley_2000", "function", "RES", "--confirmed"); time.sleep(1.0)
    print(f"R cold: {kf():.3f} {kf():.3f} ohm", flush=True)
    lab("set", "keithley_2000", "function", "VOLT:DC", "--confirmed")
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 12"); cmd("range auto"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("acq start", 0.8); cmd("vout 7", 1.0); t0 = time.time(); cmd("acq stats", 0.4)
    while time.time() - t0 < 15:
        time.sleep(0.8); v = kf()
        out = cmd("acq stats", 0.4)
        m = [l for l in out.split("\n") if "IN1 INA_IN_MID" in l]
        print(f"T {time.time() - t0:4.1f} s  Keithley {v:.5f} V  IN1 {m[0].split('mean')[1].split('V')[0].strip() if m else '-'} V", flush=True)
    cmd("acq stop", 0.5); off(); time.sleep(0.2)
    lab("set", "keithley_2000", "function", "RES", "--confirmed")
    t1 = time.time()
    for _ in range(12):
        print(f"R hot +{time.time() - t1:4.1f} s: {kf():.3f} ohm", flush=True); time.sleep(0.5)
finally:
    cmd("acq stop", 0.5); off()
