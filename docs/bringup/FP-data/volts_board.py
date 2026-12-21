# New H417 (12-21): output 1-15 V and back, no load, 100 mA limit, read by the board itself (TPC51701 IN3 and ADS1115 taps). No Keithley.
import serial, time, re
s = serial.Serial("COM17", 921600, timeout=0.05)
def cmd(c, wait=0.6):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.time(); b = b""
    while time.time() - t < wait: b += s.read(4096)
    return b.decode("ascii", "replace").replace("\r", "").strip()
def num(pat, txt):
    m = re.search(pat, txt); return float(m.group(1)) if m else float("nan")
def off():
    for c in ("vout 0", "k1 0", "en cos 0", "en lmr 0"): cmd(c, 0.5)
bad = 0
try:
    f = cmd("faults", 0.5); print("faults before:", f.split("counts")[0].replace("\n", " "), flush=True)
    for c, w in (("clear", 0.3), ("vout 0", 0.3), ("en lmr 1", 0.8), ("iset ma 100", 0.4), ("range auto", 0.4), ("en cos 1", 1.5), ("k1 1", 1.5)):
        o = cmd(c, w); print("> " + c + " | " + o.replace("\n", " | ")[:200], flush=True)
    for v in (1, 2, 3.3, 5, 8, 10, 12, 15, 10, 5, 1):
        o = cmd(f"vout {v}", 0.6); time.sleep(1.2)
        a = cmd("adc 3", 0.4); d = ""
        for _ in range(4):
            d = cmd("ads", 1.2)
            if "SENSE+" in d and "OUT+" in d: break
        fl = cmd("faults", 0.4)
        out_tpc = num(r"OUT\+ ([0-9.]+) V", a); out_ads = num(r"OUT\+\s+([0-9.]+) V", d); sen = num(r"SENSE\+\s+([0-9.]+) V", d)
        live = fl.split("counts")[0].split(":", 1)[-1].strip().replace("\n", " ")
        ok = abs(out_tpc - v) <= 0.03 + 0.004 * v and abs(out_ads - v) <= 0.05 + 0.005 * v and "none" in live and "TRIP" not in o
        bad += not ok
        print(f"{v:5} V: TPC OUT+ {out_tpc:.4f}  ADS OUT+ {out_ads:.4f}  SENSE+ {sen:.4f}  faults {live}  {'ok' if ok else 'BAD'}", flush=True)
        if not ok: break
finally:
    off(); time.sleep(0.5)
    print("after off:", cmd("adc 3", 0.4).replace("\n", " "), "|", cmd("faults", 0.4).split("counts")[0].replace("\n", " "), flush=True)
    print("RESULT", "PASS" if bad == 0 else "FAIL", flush=True)
