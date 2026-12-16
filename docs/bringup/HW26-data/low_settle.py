# HW-26: LOW after a step: how long until mean and OUT+ stand still, noise each second. K1 open.
import re, sys, time
src = open("noise_table.py", encoding="utf-8").read().split("volts =")[0]; exec(src)
try:
    cmd("clear"); cmd("vout 0"); cmd("range auto"); cmd("en lmr 1", r"PG_LMR HIGH"); cmd("iset ma 100")
    if "PASS, LDO on" not in cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off"): raise SystemExit("## LDO not on")
    cmd("acq start", r"acq running[^\n]*\n")
    for u in (5, 10):
        cmd("range high"); cmd(f"vout {u}"); time.sleep(0.3); cmd("range low"); t = time.time()
        for k in range(6):
            o = cmd("acq noise 500", r"noise end"); st = cmd("acq stats")
            f = {int(a): int(n) / 4e6 for a, n in re.findall(r"IN\d (\d+) SPS n \d+ +(\d+) nV", o)}
            print(f"## {u} V t={time.time()-t:.1f} s " + " ".join(f"{a}:{n*1000:.3f}" for a, n in f.items()) + " uA", flush=True)
            if k in (0, 5): print(st.replace("\r", ""), cmd(f"adc 0", r" V"), cmd("adc 3", r" V"), cmd("range"), flush=True)
finally:
    cmd("acq stop", r"stopped"); cmd("vout 0"); time.sleep(0.2); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0", r"PG_LMR LOW")
    print("##", cmd("faults").replace("\r", "").replace("\n", " "), f"total {time.time()-T0:.1f} s", flush=True)
