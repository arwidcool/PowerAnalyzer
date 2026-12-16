# HW-26 26.14: LOW noise at 400 kSPS, K1 open, 1/5/10/15 V, pump on and off; log 2048 at 5 V pump off; then MID, HIGH at 5 V. Stops if the output is not at the setpoint.
import re, time
exec(open(__file__.replace("\\","/").replace("HW26-data/noise_k1open2.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def st(tag,v):
    cmd("acq stats",0.4); time.sleep(0.8); o=cmd("acq stats",0.7).replace("\n"," ")
    m=re.search(r"I mean .*?rms [\d.]+ \w+",o); u=re.search(r"OUT\+ mean ([\d.]+)",o); w=re.search(r"24 V in mean [\d.]+ V +min [\d.]+",o)
    print(f"## {tag}: {m.group(0) if m else 'no reading'} | OUT+ {u.group(1) if u else '?'} | {w.group(0) if w else ''}",flush=True)
    if not u or abs(float(u.group(1))-v)>0.1: raise SystemExit("output not at the setpoint, stopped")
try:
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range low",0.5); cmd("acq start",1.2)
    for v in (1,5,10,15):
        cmd(f"vout {v}",0.8); time.sleep(0.4); st(f"LOW {v} V pump on",v)
        cmd("pump 0",0.6); st(f"LOW {v} V pump off",v)
        if v==5: cmd("log 2048",11.0)
        cmd("pump 1",0.8); cmd("range low",0.5)
    cmd("vout 5",0.8)
    for r in ("mid","high"): cmd(f"range {r}",0.6); st(f"{r.upper()} 5 V",5)
    cmd("range auto",0.4); cmd("acq stop",0.6)
finally:
    cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); cmd("faults",0.4)
