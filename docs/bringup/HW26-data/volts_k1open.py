# HW-26 26.10: 1-15 V with K1 open, read by the board (OUT+), limit 100 mA. COS_ADJ on the scope (x10) at 0 and 5 V. Stops on the first bad point.
import re, sys, time
exec(open(__file__.replace("\\","/").replace("HW26-data/volts_k1open.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
D=__file__.replace("\\","/").rsplit("/",1)[0]; T=D.split("/docs/")[0]+"/tools/scope_meas.py"
def off(): cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3)
def view(n,v):
    r=subprocess.run([sys.executable,"-u",T,f"{D}/{n}.png","0.001",v,"x10"],capture_output=True,text=True,timeout=60); print(n,(r.stdout+r.stderr).strip()[-420:],flush=True)
def rd():
    m=re.search(r"OUT\+ ([\d.]+) V",cmd("ovp",0.4)); return float(m.group(1)) if m else float("nan")
try:
    cmd("clear",0.3); cmd("vout 0",0.3); view("adj_off2","1.28")
    cmd("en lmr 1",0.8); cmd("iset ma 100"); cmd("range auto"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    for v in (1,2,3.3,5,8,10,12,15,10,5,1):
        cmd(f"vout {v}",0.6); time.sleep(1.2); a=[rd() for _ in range(3)]; ok=abs(sum(a)/3-v)<=0.03+0.006*v and max(a)-min(a)<0.03
        print(f"{v} V: board reads {a}  {'ok' if ok else 'BAD'}",flush=True)
        if not ok: raise SystemExit("stopped")
    cmd("faults",0.4)
finally: off(); cmd("faults",0.5)
