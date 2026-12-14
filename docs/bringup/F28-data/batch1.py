# F28 batch 1: S12, S14 (EEPROM/cal store), S13/S15 (sense, rails), S11 (interlocks, discharge on the board caps).
# Bench: 93 k pot + Keithley DCV across the posts, KP184 off. Limit 100 mA (27.12: a low limit trips fold on ramps).
import time
exec(open(__file__.replace("F28-data\\batch1.py", "F27-data\\ramptest.py").replace("F28-data/batch1.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def H(t): print(f"\n=== {t}", flush=True)
def up(v):
    cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8); cmd(f"vout {v}", 1.0)
try:
    lab("set", "keithley_2000", "function", "VOLT:DC", "--confirmed")
    cmd("clear", 0.3)
    H("12.0 check"); cmd("check", 1.5)
    H("12.1 output off"); [cmd(f"adc {c}") for c in (0, 1, 2)]
    cmd("acq start", 1.2); cmd("acq stats", 0.8); time.sleep(1); cmd("acq stats", 0.8)
    H("12.2 15 V"); cmd("acq stop"); up(15); time.sleep(1)
    cmd("adc 3"); print(f"KEITHLEY {kf():.4f} V", flush=True)
    cmd("acq start", 1.2); cmd("acq stats", 0.8); time.sleep(1); cmd("acq stats", 0.8); cmd("adc 3")
    H("12.3 adc 4"); cmd("acq status", 0.8); cmd("adc 4"); cmd("acq status", 0.8)
    H("12.5 10 s"); cmd("acq stats", 0.8); time.sleep(10); cmd("acq stats", 0.8); cmd("acq status", 0.8)
    H("12.5c DAC"); cmd("acq status", 0.8)
    for v in (10, 5, 10): cmd(f"vout {v}", 1.2)
    cmd("acq status", 0.8); cmd("fold", 0.5); cmd("faults", 0.5)
    H("12.6 noise 5 V"); cmd("vout 5", 1.2)
    for r in ("low", "mid", "high"):
        cmd(f"range {r}", 0.6); cmd("acq stats", 0.8); time.sleep(1); cmd("acq stats", 0.8)
    cmd("range auto", 0.5)
    H("12.7 log 10 V"); cmd("vout 10", 1.2); cmd("log 400", 3.0)
    H("12 end"); cmd("acq stop", 0.8); cmd("adc 3"); cmd("spi", 0.5); off()
    H("S14 EEPROM"); cmd("i2c", 1.0); cmd("eeprom", 0.6); cmd("eeprom test", 1.5)
    cmd("cal show", 0.8); cmd("cal set vg 1000"); cmd("cal set vo -500"); cmd("cal set i1 3300"); cmd("cal show", 0.8)
    cmd("cal save", 1.0); cmd("cal save", 1.0); cmd("cal load", 1.0)
    cmd("reboot", 4.0); cmd("boot", 1.5); cmd("cal show", 0.8)
    cmd("cal default", 0.6); cmd("cal show", 0.8); cmd("reboot", 4.0); cmd("cal show", 0.8)
    cmd("set autodis 1", 0.5); cmd("set save", 1.0); cmd("reboot", 4.0); cmd("dis", 0.5)
    cmd("set autodis 0", 0.5); cmd("set save", 1.0)
    H("S14 restore zero cal"); cmd("cal default", 0.6); cmd("cal save", 1.0); cmd("cal save", 1.0); cmd("cal show", 0.8)
    H("S13 sense, S15 rails"); cmd("ads", 0.8); cmd("rails", 0.8); cmd("sense 1", 0.5); cmd("sense", 0.5)
    up(5); time.sleep(1); cmd("sense", 0.6); print(f"KEITHLEY {kf():.4f} V", flush=True)
    time.sleep(2); cmd("sense", 0.6); cmd("selftest", 2.0); cmd("ads", 0.8); cmd("dis", 0.5); cmd("sense", 0.6)
    cmd("faults", 0.5); cmd("sense 0", 0.5); print(f"KEITHLEY sense off {kf():.4f} V", flush=True)
    H("S11 interlocks + discharge"); cmd("dis", 0.5); cmd("vout 15", 1.2)
    cmd("dis 1", 0.6)                                   # 11.1b: refused, LDO on
    cmd("en cos 0", 0.6); print(f"KEITHLEY after en cos 0 {kf():.4f} V", flush=True)
    cmd("dis 1", 0.3); cmd("en cos 1", 0.3); cmd("vout 5", 0.3); cmd("k1 1", 0.3)   # 11.6: refused while running
    time.sleep(1.5); cmd("dis", 0.5); print(f"KEITHLEY after dis {kf():.4f} V", flush=True)
    cmd("dis 1", 0.2); cmd("dis 0", 0.5); cmd("dis", 0.5)                            # 11.5 stop
    H("S11 auto"); up(15); cmd("dis auto 1", 0.5); cmd("en cos 0", 2.0); cmd("dis", 0.5)
    print(f"KEITHLEY after auto {kf():.4f} V", flush=True); cmd("dis auto 0", 0.5); cmd("boot", 1.5); cmd("faults", 0.5)
finally:
    off(); cmd("range auto", 0.3); cmd("dis 0", 0.3)
