# HW-26: LOW noise at 15 V with the pump on, off, on. K1 open, settled.
import re, time
src = open("noise_table.py", encoding="utf-8").read().split("volts =")[0]; exec(src)
try:
    cmd("clear"); cmd("vout 0"); cmd("range auto"); cmd("en lmr 1", r"PG_LMR HIGH"); cmd("iset ma 100")
    if "PASS, LDO on" not in cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off"): raise SystemExit("## LDO not on")
    cmd("acq start", r"acq running[^\n]*\n"); cmd("range high"); cmd("vout 15"); time.sleep(0.3); cmd("range low"); time.sleep(3)
    for p in ("on", "off", "on"):
        if p == "off": cmd("pump test 1"); cmd("pump 0")
        else: cmd("pump test 0")
        time.sleep(1.5); st = cmd("pump"); o = cmd("acq noise 1000", r"noise end")
        print(f"## 15 V, pump {p}: " + " ".join(f"{a}:{int(n)/4000:.0f}" for a, n in re.findall(r"IN0 (\d+) SPS n \d+ +(\d+) nV", o)) + " nA | " + " ".join(st.split())[:110], flush=True)
finally:
    cmd("pump test 0"); cmd("acq stop", r"stopped"); cmd("vout 0"); time.sleep(0.3); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0", r"PG_LMR")
    print("##", " ".join(cmd("en").split()), "|", " ".join(cmd("faults").split()), f"| total {time.time()-T0:.1f} s", flush=True)
