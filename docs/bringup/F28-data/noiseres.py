# F28: low-range noise with a precision 100 k instead of the pot (28.29 repeat).
# Was batch 1: S12, S14 (EEPROM/cal store), S13/S15 (sense, rails), S11 (interlocks, discharge on the board caps).
# Bench: 93 k pot + Keithley DCV across the posts, KP184 off. Limit 100 mA (27.12: a low limit trips fold on ramps).
import time
exec(open(__file__.replace("F28-data\\noiseres.py", "F27-data\\ramptest.py").replace("F28-data/noiseres.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def H(t): print(f"\n=== {t}", flush=True)
def up(v):
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8); cmd(f"vout {v}", 1.0)
try:
    lab("set", "keithley_2000", "function", "RES", "--confirmed"); time.sleep(1.5)
    R = sum(kf() for _ in range(5)) / 5
    rs = [kf() for _ in range(5)]
    print(f"R output off: {R:.1f} ohm, spread {max(rs) - min(rs):.1f} ohm", flush=True)
    if not (60e3 < R < 120e3): raise SystemExit("not the 100 k, stop")
    lab("set", "keithley_2000", "function", "VOLT:DC", "--confirmed")
    cmd("clear", 0.3); cmd("vout 0", 0.3); up(0); cmd("acq start", 1.2); cmd("range low", 0.6)
    for v in (0, 1, 5, 10):
        cmd(f"vout {v}", 1.2); time.sleep(0.5); cmd("acq stats", 0.6); time.sleep(1); out = cmd("acq stats", 0.8)
        print(f"NOISE {v} V Keithley {kf():.4f} V", flush=True)
    cmd("range auto", 0.5); cmd("acq stop", 0.8); cmd("faults", 0.5)
finally:
    off(); cmd("dis 0", 0.3)
