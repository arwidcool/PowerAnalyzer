# HW-26: noise of every range at every output rate, K1 open, pump locked. Goes on as soon as the board answers.
import re, sys, time, serial
s = serial.Serial("COM17", 921600, timeout=0.02); T0 = time.time()
def cmd(c, until=None, tmo=3.0):
    s.reset_input_buffer(); s.write((c + "\r").encode()); b = ""; t = time.time()
    while time.time() - t < tmo:
        b += s.read(4096).decode(errors="replace")
        if until is None and re.search(r"\n> ?$", b): break
        if until and re.search(until, b): break
    else: print(f"## no answer to '{c}': {b[-200:]!r}", flush=True)
    return b
volts = [float(x) for x in sys.argv[1:]] or [0, 1, 5, 10, 15]
try:
    cmd("clear"); cmd("vout 0"); cmd("range auto"); cmd("en lmr 1", r"PG_LMR HIGH"); cmd("iset ma 100")
    if "PASS, LDO on" not in cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off"): raise SystemExit("## LDO not on")
    cmd("vout 5"); time.sleep(0.2); v = {}
    for r in ("low", "mid", "high", "low"):
        cmd(f"range {r}"); time.sleep(0.05)
        v[r] = [float(re.search(r"([\d.]+) V", cmd(f"adc {c}", r"code +\d+ +[\d.]+ V")).group(1)) for c in (0, 1, 2)]
        print(f"## range {r}: IN0 {v[r][0]:.4f}  IN1 {v[r][1]:.4f}  IN2 {v[r][2]:.4f} V", flush=True)
    if v["low"][0] - v["mid"][0] < 0.15 or v["low"][0] - v["high"][0] < 0.15: raise SystemExit("## forced range does not reach the FETs, stopped")
    print(f"## forced ranges OK, {time.time()-T0:.1f} s", flush=True)
    cmd("acq start", r"acq running[^\n]*\n")
    for u in volts:
        cmd("range auto"); cmd(f"vout {u:g}"); time.sleep(0.25)
        for r in ("low", "mid", "high"):
            cmd(f"range {r}"); time.sleep(0.15)
            o = cmd("acq noise 1000", r"noise end")
            f = {int(a): int(n) for a, n in re.findall(r"IN\d (\d+) SPS n \d+ +(\d+) nV", o)}
            ch = re.search(r"noise IN(\d)", o); k = {"0": 4000.0, "1": 40.0, "2": 0.4}[ch.group(1)] if ch else 1
            st = cmd("acq stats"); m = re.search(r"OUT\+ mean ([\d.]+)", st)
            print(f"## {u:g} V {r} IN{ch.group(1) if ch else '?'} OUT+ {m.group(1) if m else '?'} uA: " + "  ".join(f"{a}:{n/1000/k*1000/1000:.6f}" if k == 1 else f"{a}:{n/1000.0/k:.5f}" for a, n in f.items()), flush=True)
    print("##", cmd("acq").replace("\r", "").replace("\n", " "), flush=True)
finally:
    cmd("acq stop"); cmd("vout 0"); time.sleep(0.2); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0")
    print("##", cmd("faults").replace("\r", "").replace("\n", " "), f"total {time.time()-T0:.1f} s", flush=True)
