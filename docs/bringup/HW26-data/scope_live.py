# HW-26 26.8: live (auto) scope view of COS_ADJ, x10: buck off, buck on, LDO on at VSET 0. K1 open.
import time, sys
exec(open(__file__.replace("\\","/").replace("HW26-data/scope_live.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
D=__file__.replace("\\","/").rsplit("/",1)[0]; T=D.split("/docs/")[0]+"/tools/scope_meas.py"
def off(): cmd("vout 0",0.4); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3)
def view(n,tb):
    r=subprocess.run([sys.executable,"-u",T,f"{D}/{n}.png",tb,"1.28","x10"],capture_output=True,text=True,timeout=60); print(n,tb,(r.stdout+r.stderr).strip()[-420:],flush=True)
try:
    cmd("clear",0.3); cmd("vout 0",0.3); view("adj_off","0.001")
    cmd("en lmr 1",0.8); cmd("iset ma 100",0.4); view("adj_buck","0.001")
    cmd("en cos 1",1.5); cmd("ovp",0.4); view("adj_ldo","0.001"); cmd("ovp",0.4); cmd("faults",0.4)
finally: off(); cmd("faults",0.5)
