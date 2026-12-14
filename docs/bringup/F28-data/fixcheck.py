# F28: recheck of the 28.31/28.32 fixes (sense start, auto discharge, pump off). 100 k resistor on the posts.
# Was batch 1: S12, S14 (EEPROM/cal store), S13/S15 (sense, rails), S11 (interlocks, discharge on the board caps).
# Bench: 93 k pot + Keithley DCV across the posts, KP184 off. Limit 100 mA (27.12: a low limit trips fold on ramps).
import time
exec(open(__file__.replace("F28-data\\fixcheck.py", "F27-data\\ramptest.py").replace("F28-data/fixcheck.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def H(t): print(f"\n=== {t}", flush=True)
def up(v):
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8); cmd(f"vout {v}", 1.0)
try:
    cmd("clear", 0.3)
    H("sense ramps"); cmd("sense 1", 0.5)
    for n in range(3):
        cmd("vout 0", 0.3); up(0); cmd("vout 5", 1.5); time.sleep(2.5); cmd("sense", 0.6)
        print(f"KEITHLEY {kf():.4f} V", flush=True); cmd("vout 10", 1.5); time.sleep(2.5); cmd("sense", 0.6); cmd("faults", 0.5)
        cmd("en cos 0", 0.6); cmd("pump", 0.5)
    cmd("sense 0", 0.5)
    H("auto discharge at 15 V"); cmd("vout 0", 0.3); up(15); time.sleep(1); print(f"KEITHLEY {kf():.4f} V", flush=True)
    cmd("dis auto 1", 0.5); cmd("en cos 0", 2.0); cmd("dis", 0.5); cmd("vout", 0.4); cmd("pump", 0.5)
    print(f"KEITHLEY after {kf():.4f} V", flush=True)
    H("re-enable after auto"); up(5); time.sleep(1); print(f"KEITHLEY {kf():.4f} V", flush=True); cmd("pump", 0.5)
    cmd("dis auto 0", 0.5); cmd("faults", 0.5)
finally:
    off(); cmd("dis 0", 0.3); cmd("pump", 0.5); cmd("faults", 0.5)
