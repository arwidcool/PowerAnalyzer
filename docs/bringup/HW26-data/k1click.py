# HW-26 26.12: K1 clicked 5 times at 2 V, limit 100 mA; Keithley on the posts, board OUT+ and sense read each time.
import sys, time
exec(open(__file__.replace("\\","/").replace("HW26-data/k1click.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def k():
    try: return f"{float(lab('get','keithley_2000','fetch')):.4f}"
    except Exception as e: return f"read failed: {e}"
try:
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("vout 2",0.8)
    for i in range(5):
        cmd("k1 1",1.2); print(f"{i+1} closed: keithley {k()} V",flush=True)
        if i==0: cmd("sense",0.5); cmd("ovp",0.4)
        cmd("k1 0",1.0); print(f"{i+1} open:   keithley {k()} V",flush=True)
    cmd("faults",0.4)
finally:
    cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); cmd("faults",0.5)
