# F28: IN1 (2 R amp) and IN0 (200 R amp) zero vs OUT+ with the pot at 100 k (under 1 mW, no heating).
# S8 cmchk method (16 x `adc N`), range low forced then mid forced, pump on; Keithley DCV across the posts.
import re, time
exec(open(__file__.replace("F28-data\\zerovout.py", "F27-data\\ramptest.py").replace("F28-data/zerovout.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def amean(ch, n=16):
    v = []
    for _ in range(n):
        s.reset_input_buffer(); s.write(f"adc {ch}\r".encode()); time.sleep(0.12)
        m = re.search(rf"IN{ch} \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", s.read(16384).decode("ascii", "replace"))
        if m: v.append(float(m.group(1)))
    return sum(v) / len(v) if v else float("nan")
try:
    lab("set", "keithley_2000", "function", "RES", "--confirmed"); time.sleep(1.5)
    R = sum(kf() for _ in range(3)) / 3
    print(f"R pot max, output off: {R:.1f} ohm", flush=True)
    if not (50e3 < R < 150e3): raise SystemExit("pot not at max, stop")
    lab("set", "keithley_2000", "function", "VOLT:DC", "--confirmed")
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 12"); cmd("range low"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    for rng in ("low", "mid"):
        cmd(f"range {rng}", 0.5)
        for v in (1, 3, 4, 5, 6, 7, 8, 9):
            cmd(f"vout {v}", 0.8); time.sleep(0.5)
            vk = kf(); i = vk / R * 1e3; a1 = amean(1); a0 = amean(0)
            print(f"ZERO {rng:3s} {v} V: Keithley {vk:.4f} V  I {i * 1000:6.1f} uA  IN1 {a1 * 1e3:7.2f} mV  IN1-40mV/mA*I {a1 * 1e3 - 40 * i:6.2f} mV  IN0 {a0 * 1e3:7.1f} mV", flush=True)
        cmd("vout 1", 0.8)
    cmd("faults", 0.5)
finally:
    off(); cmd("range auto", 0.3)
