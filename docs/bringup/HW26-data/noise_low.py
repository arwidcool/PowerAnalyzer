# HW-26: LOW noise at every rate, settled: step in HIGH, then LOW, 2.5 s rest (47 uF through 202 R). K1 open.
import re, sys, time
src = open("noise_table.py", encoding="utf-8").read().split("volts =")[0]; exec(src)
try:
    cmd("clear"); cmd("vout 0"); cmd("range auto"); cmd("en lmr 1", r"PG_LMR HIGH"); cmd("iset ma 100")
    if "PASS, LDO on" not in cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off"): raise SystemExit("## LDO not on")
    cmd("acq start", r"acq running[^\n]*\n")
    for u in (0, 1, 5, 10, 15):
        cmd("range high"); cmd(f"vout {u}"); time.sleep(0.2); cmd("range low"); time.sleep(2.5); cmd("acq stats")
        o = cmd("acq noise 1000", r"noise end"); st = cmd("acq stats")
        f = {int(a): int(n) / 4000.0 for a, n in re.findall(r"IN0 (\d+) SPS n \d+ +(\d+) nV", o)}
        m = re.search(r"I mean ([-\d.]+ \w+)", st); v = re.search(r"OUT\+ mean ([\d.]+)", st)
        print(f"## {u} V LOW OUT+ {v and v.group(1)} I {m and m.group(1)} | " + " ".join(f"{a}:{n:.0f}" for a, n in f.items()) + " nA rms", flush=True)
finally:
    cmd("acq stop", r"stopped"); cmd("vout 0"); time.sleep(0.2); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0", r"PG_LMR LOW")
    print("##", cmd("faults").replace("\r", "").replace("\n", " "), f"total {time.time()-T0:.1f} s", flush=True)
