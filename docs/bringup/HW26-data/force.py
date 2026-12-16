# HW-26: does a forced range reach the FETs? Pin levels, TIM1 check and pump voltage in every forced range, K1 open, 5 V.
import re, time
exec(open(__file__.replace("\\","/").replace("HW26-data/force.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def S(x): return x.replace("\r","").replace("\n"," ")
try:
    print("##",S(cmd("pins",0.8))); print("##",S(cmd("check",3.0)))
    cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range auto",0.5); cmd("vout 5",1.0)
    for r in ("auto","low","mid","high","auto","low"):
        cmd(f"range {r}",0.8); print("##",r,S(cmd("range",0.4)),S(cmd("pins",0.6)),flush=True)
        for c in (0,1,2): print("##   ",S(cmd(f"adc {c}",0.4))[:150],flush=True)
    print("##",S(cmd("check",3.0)))
finally:
    cmd("range auto",0.3); cmd("vout 0",1.0); cmd("en cos 0",0.3); cmd("en lmr 0",0.3)
