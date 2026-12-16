raise SystemExit("replaced by zero2.py: this one starts with 'cal default' and wipes the calibration")
# Zero-load table, K1 open: every OUT+ point of 'cal show zl' in LOW, MID and HIGH. 'cal save' at the end if all points took. 12-16
import re, time, serial
s = serial.Serial("COM17", 921600, timeout=0.01)
def cmd(c, w=0.1, until=None):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w:
        b += s.read(4096)
        if until and re.search(until, b.decode("utf-8", "replace")): break
    return b.decode("utf-8", "replace")
pts = [k / 2 for k in range(7)] + [3.1 + k / 10 for k in range(15)] + [5 + k / 2 for k in range(21)] + [15.2]
bad = []
try:
    for c in ("cal default", "clear", "vout 0", "k1 0", "range high", "iset ma 100"): cmd(c)
    cmd("en lmr 1", .5); r = cmd("en cos 1", .8)
    if "LDO on" not in r: raise SystemExit("LDO not on: " + r)
    print(" ".join(cmd("acq start", .4).split())[:160], flush=True)
    for k, v in enumerate(pts):
        cmd("range high"); cmd(f"vout {v:.2f}"); time.sleep(.35); out = [f"{k:2} {v:5.2f} V"]
        for r, rest in (("high", .05), ("mid", .05), ("low", .6)):
            cmd("range " + r); time.sleep(rest)
            a = cmd(f"cal step zl {r} {k}", 4, r"nA at \d+ mV|no reading|vout first|bad point"); m = re.search(r"\] (-?\d+) nA at (\d+) mV", a)
            out.append(f"{r} {m.group(1):>8} nA" if m else f"{r} FAILED {' '.join(a.split())[-60:]}")
            if not m: bad.append((k, r))
        print("  ".join(out), flush=True)
    print("failed:", bad, flush=True)
    if not bad: print(" ".join(cmd("cal save", 1.5).split()), flush=True)
finally:
    
    for c, w in (("vout 0", .6), ("acq stop", .3), ("range auto", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .2)): print(f"[{c}]", " ".join(cmd(c, w).split())[:150], flush=True)
