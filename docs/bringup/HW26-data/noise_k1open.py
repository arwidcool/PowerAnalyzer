# HW-26 26.13: current noise at 400 kSPS with K1 open (as F28 28.36 / 28.29): LOW at 0, 1, 5, 10, 15 V, log 2048 at 5 V, then MID and HIGH at 5 V.
import re, time
exec(open(__file__.replace("\\","/").replace("HW26-data/noise_k1open.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def st(tag):
    cmd("acq stats",0.6)
    for i in (1,2):
        time.sleep(1); o=cmd("acq stats",0.8)
        m=re.search(r"I mean .*?rms [\d.]+ \w+",o.replace("\n"," ")); print(f"## {tag} #{i}: {m.group(0) if m else 'no reading'}",flush=True)
try:
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range low",0.5); cmd("acq start",1.2); cmd("k1",0.4)
    for v in (0,1,5,10,15):
        cmd(f"vout {v}",1.0); time.sleep(0.5); st(f"LOW {v} V")
        if v==5: cmd("log 2048",12.0)
    cmd("vout 5",1.0)
    for r in ("mid","high"): cmd(f"range {r}",0.8); st(f"{r.upper()} 5 V")
    cmd("range auto",0.5); cmd("acq stop",0.8); cmd("faults",0.5)
finally:
    cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); cmd("faults",0.4)
