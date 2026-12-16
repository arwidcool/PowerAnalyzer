# HW-26 26.18: noise at 400 kSPS, K1 open, pump locked. LOW, MID, HIGH at 0/1/5/10/15 V with the stream on through every ramp; then the lock: 8 ramps 5-5.3-5 V, mean at 5 V each time.
import re, time
exec(open(__file__.replace("\\","/").replace("HW26-data/noise_full.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def st(tag,v):
    cmd("acq stats",0.3); time.sleep(0.5); o=cmd("acq stats",0.6).replace("\n"," ")
    m=re.search(r"I mean .*?rms [\d.]+ \w+",o); u=re.search(r"OUT\+ mean ([\d.]+).*?rms ([\d.]+ \w+)",o); w=re.search(r"24 V in mean [\d.]+ V +min [\d.]+",o)
    print(f"## {tag}: {m.group(0) if m else 'no reading'} | OUT+ {u.group(1) if u else '?'} rms {u.group(2) if u else '?'} | {w.group(0) if w else ''}",flush=True)
    if not u or abs(float(u.group(1))-v)>0.12: raise SystemExit("output not at the setpoint, stopped")
try:
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range low",0.5); cmd("acq start",1.2)
    for r in ("low","mid","high"):
        for v in (0,1,5,10,15):
            cmd(f"vout {v}",1.0); cmd(f"range {r}",0.5); st(f"{r.upper()} {v} V",v)
    cmd("range low",0.5)
    for k in range(8): cmd("vout 5.3",0.5); cmd("vout 5",0.8); st(f"lock {k}",5)
    cmd("log 2048",11.0)
    print("##",cmd("acq",0.6).replace("\n"," "),flush=True); cmd("acq stop",0.6)
finally:
    cmd("range auto",0.3); cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); cmd("faults",0.4)
