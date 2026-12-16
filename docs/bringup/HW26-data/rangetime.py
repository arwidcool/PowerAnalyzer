# Switching times of the software range, K1 open. Load = the 47 uF on OUT+ during a VSET ramp. 12-16
# time = -first * 1.25 us + counts / 200 MHz, plus the DAC pause if it lies between: first sample past the limit until the switch was made
import re, sys, time, serial
s = serial.Serial("COM17", 921600, timeout=0.005); N = int(sys.argv[1]) if len(sys.argv) > 1 else 40
def cmd(c, w=0.1, until="\n> "):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w:
        b += s.read(4096)
        if until and until.encode() in b: break
    if not b: raise SystemExit("SILENT at " + c)
    if b"PowerAnalyzer SMU" in b: raise SystemExit("RESET at " + c)
    return b.decode("utf-8", "replace")
def wait(w=.4):
    t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w:
        b += s.read(4096)
        if re.search(rb"range time: .*\n.*\n.*\n", b): break
    return b.decode("utf-8", "replace")
def one(setup, arm, go):
    for c in setup: cmd(c)
    time.sleep(.12); cmd(arm); s.reset_input_buffer(); s.write((go + "\r").encode()); r = wait()
    m = re.search(r"range time: (\S+), IN(\d), limit (\d+), frame \+(\d+) counts, first (-?\d+), DAC (-?\d+), pause (\d+)", r)
    return (m.group(1), int(m.group(2)), (-int(m.group(5)) + (int(m.group(7)) if int(m.group(5)) < int(m.group(6)) else 0)) * 1.25 + int(m.group(4)) / 200, r, int(m.group(5)) - int(m.group(6))) if m else None
def show(tag, rs):
    miss = sum(r is None for r in rs)
    for ch in sorted({r[1] for r in rs if r}):
        t = sorted(r[2] for r in rs if r and r[1] == ch); by = {r[0] for r in rs if r and r[1] == ch}
        print(f"{tag:34} out of {['LOW','MID','HIGH'][ch]:4} n {len(t):3}  min {t[0]:6.2f}  median {t[len(t)//2]:6.2f}  max {t[-1]:6.2f} us  over 15 us: {sum(x > 15 for x in t)}  {by}", flush=True)
    late = [r for r in rs if r and r[2] > 15]
    for r in late[:3]: print(r[3][r[3].index("range time"):], flush=True)
    near = sorted(r[2] for r in rs if r and r[4] >= 6)
    if near: print(f"{'  no DAC write near the crossing':34} n {len(near)}  median {near[len(near)//2]:.2f}  max {near[-1]:.2f} us", flush=True)
    if miss: print(f"{tag:34} no switch seen: {miss}", flush=True)
try:
    for c in ("clear", "vout 0", "k1 0", "range auto", "range limit mid 40", "iset ma 1000"): cmd(c)
    cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); cmd("vout 5", .6, None)
    print(" ".join(cmd("range extend", .5, None).split())[:230], flush=True)
    r = one(["vout 5"], "range time", "vout 5.4"); print(r[3] if r else "no mark", flush=True)
    show("up, ramp 1 V/ms at 5 V", [one(["vout 5"], "range time", "vout 5.4") for _ in range(N)])
    show("down after the ramp", [one(["vout 5"], "range time down", "vout 5.4") for _ in range(N)])
    show("up, high on the same ramp", [one(["vout 5"], "range time high", "vout 5.4") for _ in range(N)])
    cmd("range limit mid 20", .5, None)
    show("up, mid limit 20 mA, 5 to 10 V", [one(["vout 5"], "range time high", "vout 10") for _ in range(N)])
    show("down after it", [one(["vout 5"], "range time down", "vout 10") for _ in range(N)])
finally:
    for c, w in (("range limit mid 40", .5), ("range extend 1", .2), ("acq stats", .6), ("vout 0", .6), ("acq stop", .3), ("range auto", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .3), ("retain", .4)): print(f"[{c}]", " ".join(cmd(c, w, None).split())[:200], flush=True)
