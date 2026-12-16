# HW-26: 0 to V ramp over 1.2 s, K1 open, sampler on, no log: OUT+ polled on the console every 12 ms.
import re, sys, time, serial
s = serial.Serial("COM17", 921600, timeout=0.002)
def cmd(c, w=0.25):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w: b += s.read(4096)
    return b.decode("utf-8", "replace")
def ramp(to, rng, ma):
    cmd("clear"); cmd("vout 0", .1); cmd("range " + rng, .1); cmd("en lmr 1", .5); cmd(f"iset ma {ma}", .1); r = cmd("en cos 1", .6)
    if "LDO on" not in r: print("## LDO not on", r); return
    cmd("acq start", .3); s.reset_input_buffer(); t0 = time.perf_counter(); s.write(f"vout {to}\r".encode()); b = ""; row = []; nxt = .012
    while (t := time.perf_counter() - t0) < 1.2:
        if t >= nxt: s.write(b"adc 3\r"); nxt += .012 if t < .25 else .06
        b += s.read(4096).decode("utf-8", "replace")
        while (m := re.search(r"OUT\+ ([\d.]+) V", b)): row.append((t * 1e3, float(m.group(1)))); b = b[m.end():]
    print(f"## {rng} 0 to {to} V, limit {ma} mA: " + " ".join(f"{a:.0f}:{v:.2f}" for a, v in row), flush=True)
    print("   ", " ".join(cmd("vset").split())[:170], "|", " ".join(cmd("faults").split())[:70], flush=True)
    cmd("vout 0", .3); cmd("acq stop", .1)
try:
    for a in ((5, "high", 100), (14, "high", 100), (14, "auto", 100), (14, "high", 1000), (5, "auto", 100)): ramp(*a)
    print("## cores:", " ".join(cmd("cores", .4).split())[:500])
finally:
    cmd("vout 0", .3); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0"); print("## off")
