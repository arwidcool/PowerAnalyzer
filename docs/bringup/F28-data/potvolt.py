# F28: stream current vs V/R. Pot across the posts (983 R, Keithley ohms), Keithley DCV across it. 1/3/5/7 V, limit 12 mA (<= 50 mW).
import time
exec(open(__file__.replace("F28-data\\potvolt.py", "F27-data\\ramptest.py").replace("F28-data/potvolt.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
try:
    lab("set", "keithley_2000", "function", "RES", "--confirmed"); time.sleep(1.0)
    rs = [kf() for _ in range(3)]; R = sum(rs) / 3
    print(f"R with clips on, output off: {R:.3f} ohm ({min(rs):.3f}-{max(rs):.3f})", flush=True)
    if not (500 < R < 2000): raise SystemExit("R out of range, stop")
    lab("set", "keithley_2000", "function", "VOLT:DC", "--confirmed"); lab("set", "keithley_2000", "autorange_dcv", "true", "--confirmed")
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 12"); cmd("range auto"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("acq start", 0.8)
    for v in (1, 3, 5, 7):
        cmd(f"vout {v}", 1.0); time.sleep(1.5)
        cmd("acq stats", 0.4); time.sleep(1.0)
        vk = sum(kf() for _ in range(3)) / 3
        lines = [l.strip() for l in cmd("acq stats", 0.4).split("\n")]
        cur = [(lines[i - 1].split()[0], l.split("min")[0].replace("I mean", "").strip(), l.split("rms")[-1].strip())
               for i, l in enumerate(lines) if l.startswith("I mean") and i > 0]
        print(f"POINT {v} V: Keithley {vk:.5f} V -> I {vk / R * 1000:.4f} mA | board " +
              " ; ".join(f"{c[0]} {c[1]} (rms {c[2]})" for c in cur), flush=True)
    cmd("faults", 0.5)
finally:
    cmd("acq stop", 0.5); off(); time.sleep(0.5)
    print("after off: keithley", lab("get", "keithley_2000", "fetch_fresh"), "V", flush=True)
