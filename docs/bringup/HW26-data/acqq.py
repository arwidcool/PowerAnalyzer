# HW-26 26.15: pause queue overflow check. Board idle first (counters of the last run), then one 5 -> 10 V ramp with the stream on, K1 open.
import time
exec(open(__file__.replace("\\","/").replace("HW26-data/acqq.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
cmd("acq",0.6)
try:
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range low",0.5); cmd("acq start",1.2); cmd("acq",0.6)
    for v in (5,10,5,10):
        cmd(f"vout {v}",1.2); cmd("acq",0.6); f=cmd("faults",0.4)
        if "live   : none" not in f: print("## FAULT at",v,flush=True); break
    cmd("acq stop",0.6)
finally:
    cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); cmd("faults",0.4)
