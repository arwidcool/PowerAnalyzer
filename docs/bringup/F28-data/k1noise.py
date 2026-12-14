# F28: low-range noise at 5 V with K1 closed vs open (is it the output side?), plus a 2048-sample log. 100 k + Keithley on the posts.
# Was batch 1: S12, S14 (EEPROM/cal store), S13/S15 (sense, rails), S11 (interlocks, discharge on the board caps).
# Bench: 93 k pot + Keithley DCV across the posts, KP184 off. Limit 100 mA (27.12: a low limit trips fold on ramps).
import time
exec(open(__file__.replace("F28-data\\k1noise.py", "F27-data\\ramptest.py").replace("F28-data/k1noise.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def H(t): print(f"\n=== {t}", flush=True)
def up(v):
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8); cmd(f"vout {v}", 1.0)
try:
    cmd("clear", 0.3); cmd("vout 0", 0.3); up(5); time.sleep(1); cmd("range low", 0.5); cmd("acq start", 1.2)
    for tag, c in (("K1 closed", None), ("K1 open", "k1 0"), ("K1 closed again", "k1 1")):
        H(tag)
        if c: cmd(c, 1.0)
        cmd("k1", 0.4); cmd("acq stats", 0.6); time.sleep(1); cmd("acq stats", 0.8); cmd("log 2048", 12.0)
    cmd("range auto", 0.5); cmd("acq stop", 0.8); cmd("faults", 0.5)
finally:
    off(); cmd("dis 0", 0.3)
