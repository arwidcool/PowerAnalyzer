# F28: low-range noise vs averaged output rate, 400 kSPS to 100 SPS. 5 V, range low, 100 k on the posts. 12 x log 2048 + 40 short acq stats windows.
# Was batch 1: S12, S14 (EEPROM/cal store), S13/S15 (sense, rails), S11 (interlocks, discharge on the board caps).
# Bench: 93 k pot + Keithley DCV across the posts, KP184 off. Limit 100 mA (27.12: a low limit trips fold on ramps).
import time
exec(open(__file__.replace("F28-data\\avgnoise.py", "F27-data\\ramptest.py").replace("F28-data/avgnoise.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def H(t): print(f"\n=== {t}", flush=True)
def up(v):
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8); cmd(f"vout {v}", 1.0)
try:
    cmd("clear", 0.3); cmd("vout 0", 0.3); up(5); time.sleep(1); cmd("range low", 0.5); cmd("acq start", 1.2)
    H("logs")
    for n in range(12):
        cmd("log 2048", 12.0)
    H("short windows")
    cmd("acq stats", 0.3)
    for n in range(40):
        cmd("acq stats", 0.05)
    cmd("range auto", 0.5); cmd("acq stop", 0.8); cmd("faults", 0.5)
finally:
    off(); cmd("dis 0", 0.3)
