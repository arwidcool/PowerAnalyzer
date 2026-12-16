# HW-26 26.2: LDO switch-on at VSET 0, K1 open all the time. Is the OUT+ bump repeatable? Keithley on the posts sees nothing.
import time
exec(open(__file__.replace("\\","/").replace("HW26-data/encos2.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def off(): cmd("vout 0",0.4); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3)
try:
    for n in range(2):
        print(f"=== try {n+1}",flush=True); cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100",0.4)
        cmd("ovp",0.4); out=cmd("en cos 1",1.5); cmd("ovp",0.4); cmd("supply",0.4)
        if "TRIP" not in out: time.sleep(1); cmd("ovp",0.4); cmd("faults",0.4)
        off(); time.sleep(1.5)
finally: off(); cmd("faults",0.5)
