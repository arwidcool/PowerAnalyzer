# F28 batch 3: S11 redo (vout 0 before enable) and low-range noise vs OUT+ (pot current 0 at 0 V).
# Was batch 1: S12, S14 (EEPROM/cal store), S13/S15 (sense, rails), S11 (interlocks, discharge on the board caps).
# Bench: 93 k pot + Keithley DCV across the posts, KP184 off. Limit 100 mA (27.12: a low limit trips fold on ramps).
import time
exec(open(__file__.replace("F28-data\\batch3.py", "F27-data\\ramptest.py").replace("F28-data/batch3.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def H(t): print(f"\n=== {t}", flush=True)
def up(v):
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8); cmd(f"vout {v}", 1.0)
try:
    cmd("clear", 0.3); cmd("vout 0", 0.3); up(0)
    H("noise low range vs OUT+"); cmd("acq start", 1.2); cmd("range low", 0.6)
    for v in (0, 1, 5, 10):
        cmd(f"vout {v}", 1.2); time.sleep(0.5); cmd("acq stats", 0.6); time.sleep(1); cmd("acq stats", 0.8)
    cmd("range auto", 0.5); cmd("acq stop", 0.8)
    H("S11 redo"); cmd("vout 15", 1.2); cmd("dis 1", 0.5)
    cmd("vout 0", 1.0); cmd("en cos 0", 0.6); cmd("dis 1", 0.3); cmd("en cos 1", 0.3); cmd("vout 5", 0.3); cmd("k1 1", 0.3)
    time.sleep(1.5); cmd("dis", 0.5); cmd("vout 0", 0.3)
    cmd("dis 1", 0.2); cmd("dis 0", 0.5); cmd("dis", 0.5)
    H("S11 auto redo"); up(15); cmd("dis auto 1", 0.5); cmd("en cos 0", 2.0); cmd("dis", 0.5)
    cmd("dis auto 0", 0.5); cmd("faults", 0.5)
    H("pump after off"); off(); cmd("pump", 0.5); cmd("range auto", 0.3); cmd("pump", 0.5)
finally:
    off(); cmd("dis 0", 0.3)
