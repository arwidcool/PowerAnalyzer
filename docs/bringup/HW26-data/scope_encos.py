# HW-26 26.7: scope CH1 on COS_ADJ (right end of R58), x10, one shot per LDO switch-on, K1 open, VSET 0.
# Falling edge at 1.15 V first; nothing caught = the pin does not dip, then rising edge at 1.45 V.
import time, sys, threading
exec(open(__file__.replace("\\","/").replace("HW26-data/scope_encos.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
D=__file__.replace("\\","/").rsplit("/",1)[0]; T=D.split("/docs/")[0]+"/tools/scope_meas.py"
def off(): cmd("vout 0",0.4); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3)
def shot(name,args):
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100",0.4)
    p=subprocess.Popen([sys.executable,"-u",T,f"{D}/{name}.png","0.0002","1.28","x10","wait=8",*args],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    r=""
    for l in p.stdout:
        print("scope:",l.rstrip(),flush=True); r+=l
        if l.startswith("armed"): cmd("en cos 1",1.5)
    p.wait(); off(); return "single STOP" in r or "single TD" in r
try:
    if not shot("cosadj_fall",["single=1.15","lo=0.7"]): shot("cosadj_rise",["single=1.45","lo=1.9","rise"])
finally: off(); cmd("faults",0.5)
