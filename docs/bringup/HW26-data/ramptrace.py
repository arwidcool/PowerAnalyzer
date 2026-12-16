# HW-26: whole 0 to V ramp, pieced from raw logs taken later each time (the log shows the 2.5 ms BEFORE it was asked). K1 open, 100 mA.
import re, sys, time, numpy as np
src = open("noise_table.py", encoding="utf-8").read().split("volts =")[0]; exec(src)
TO = float(sys.argv[1]) if len(sys.argv) > 1 else 14
def on():
    cmd("clear"); cmd("vout 0"); cmd("en lmr 1", r"PG_LMR HIGH|PG_LMR high"); cmd("iset ma 100"); r = cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off")
    if "LDO on" not in r: raise SystemExit("## LDO not on: " + r)
try:
    cmd("range auto"); on(); cmd("acq start", r"acq running[^\n]*\n")
    # no log at all
    for k in range(3):
        time.sleep(0.4); cmd(f"vout {TO:g}"); time.sleep(0.3); f = cmd("faults"); a = cmd("adc 3", r"OUT\+ [\d.]+ V")
        print(f"## no log, ramp {k}: {'ok' if re.search('live.*none', f) else 'TRIP'} {re.findall(r'OUT. [0-9.]+ V', a)}", flush=True); cmd("vout 0")
    for dly in (2.5, 5, 7.5, 10, 12.5, 15, 17.5, 20, 25):
        time.sleep(0.5); s.reset_input_buffer(); s.write(f"vout {TO:g}\r".encode()); t = time.perf_counter()
        while time.perf_counter() - t < dly / 1000: pass
        o = cmd("log 2048", r"log end", 6)
        a = np.array([(int(i), int(c), int(x)) for i, c, x in re.findall(r"(?m)^[> ]*(\d+)\s+[\d.]+ us\s+IN(\d)\s+(\d+)\s", o)], float); v = a[a[:, 1] == 3]
        y = v[:, 2] * 2.5 / 65536 * 6.4945; x = v[:, 0] * 1.25e-3 - 2.56 + dly
        w = re.findall(r"OVP window [^\r\n]*|OVP TRIP[^\r\n]*", o)
        print(f"## log at {dly} ms | " + " ".join(f"{x[j]:.1f}:{y[j]:.2f}" for j in range(0, len(x), 120)) + " | " + (" ".join(w) or "no trip"), flush=True)
        f = cmd("faults")
        if not re.search("live.*none", f): on()
        else: cmd("vout 0")
finally:
    cmd("acq stop", r"stopped"); cmd("vout 0"); time.sleep(0.3); cmd("en cos 0"); cmd("en lmr 0", r"PG_LMR")
    print("##", " ".join(cmd("faults").split()), f"total {time.time()-T0:.1f} s", flush=True)
