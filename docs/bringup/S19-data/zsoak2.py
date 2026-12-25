# zsoak2.py out.txt "V:s,V:s,..." [k1]: voltage steps through the live page's spool (pspool.py), so the page keeps every reading.
# Relay closed (OUTP ON), nothing on the posts. Reads the page's own log: every 0.1 s reading, none lost to a second client.
# Per step: worst single 0.1 s reading in the first second, then the mean by time after the step, nA. Against the mean of the
# 2 s before the step (the first step: against 0). Changes no table. Ends with the output off. Faults by a short SCPI query.
import sys,time,socket,statistics as S
import pspool
seq=[(float(a.split(":")[0]),float(a.split(":")[1])) for a in sys.argv[2].split(",")]
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
def q(*cmds):
    s=socket.create_connection((__import__('os').environ.get('PA_IP','192.168.0.104'),5025),3); s.settimeout(4); f=s.makefile("rb"); r=[]
    for c in cmds:
        s.sendall((c+"\n").encode()); r.append(f.readline().decode().strip())
    s.close(); return r
f0,idn=q("SYST:FAUL?","*IDN?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S")+"  "+idn[:70]+"  "+" ".join(sys.argv[2:]))
pspool.scpi("CURR 0.1",f"VOLT {seq[0][0]:.3f}"); time.sleep(0.5)
T0=time.time(); marks=[]
try:
    pspool.scpi("OUTP ON")
    for n,(v,dw) in enumerate(seq):
        if n: pspool.scpi(f"VOLT {v:.3f}")
        t0=time.time(); marks.append((t0,v,dw))
        while time.time()-t0<dw:
            time.sleep(1.0)
            r=pspool.readings(time.time()-1.05)
            if r: print(f"  {time.time()-T0:6.1f} s  {v:5.2f} V  {r[-1][1]:8.4f} V  {S.mean(x[2] for x in r):+9.1f} nA",flush=True)
        f=q("SYST:FAUL?")[0]
        if not f.startswith("0"): P("FAULT, readings from here invalid: "+f); break
finally:
    pspool.scpi("OUTP OFF","VOLT 0"); time.sleep(0.6)
    P("fault "+" OUTP? ".join(q("SYST:FAUL?","OUTP?"))+"  "+time.strftime("%H:%M:%S"))
ev=[(t,x) for t,x in pspool.events(T0-1) if x.startswith("VOLT") or x.startswith("OUTP ON")]
rd=pspool.readings(T0-3)
for t,v,i in rd: lg.write(f"{t-T0:.2f} {v:.5f} {i:.1f}\n")
lg.close()
W=[(0.1,0.3),(0.3,1),(1,2),(2,3),(3,5),(5,7),(7,10),(10,15),(15,20),(20,25),(25,30),(30,40)]
def mean(xs):
    xs=list(xs); return S.mean(xs) if xs else float("nan")
P("readings %d, %.1f per s" % (len(rd), len(rd)/max(1e-9,rd[-1][0]-rd[0][0]) if rd else 0))
P("step        dwell | worst 0.1 s in the first 1 s | mean by seconds after the step, less the 2 s before it, nA")
P("                  |                             | "+" ".join(f"{a:>4g}-{b:<3g}" for a,b in W)+" | last 5 s as read | sd 0.1 s")
allw=[]; prev=None
for n,(t0,v,dw) in enumerate(marks):
    te=[t for t,x in ev if abs(t-t0)<1.0]; ts=te[0] if te else t0      # when the page sent it
    ref=mean(i for t,_,i in rd if ts-2.0<=t<ts-0.05) if n else 0.0
    seg=[(t-ts,i-ref) for t,_,i in rd if ts<=t<ts+dw-0.3]
    first=[(abs(i),i,t) for t,i in seg if 0.05<=t<1.0]
    w0=max(first,default=(0,0,0))
    cells=[]
    for a,b in W:
        x=[i for t,i in seg if a<=t<b]
        if x and a<dw-0.3: cells.append(f"{mean(x):+8.0f}"); allw.append((abs(mean(x)),mean(x),a,prev,v))
        else: cells.append("       .")
    last=[i+ref for t,i in seg if t>=dw-5.3]
    P(f"{'on' if prev is None else format(prev,'g'):>4}>{v:<5g} {dw:4.0f} s | {w0[1]:+9.0f} at {w0[2]:4.2f} s        | "+" ".join(cells)+f" | {mean(last):+8.1f}        | {S.pstdev(last) if len(last)>1 else 0:6.1f}")
    prev=v
allw.sort(reverse=True)
P("worst windows: "+"; ".join(f"{m:+.0f} nA at {a:g} s after {('on' if p is None else format(p,'g'))}>{v:g}" for _,m,a,p,v in allw[:6]))
for lim in (5,20,50): P(f"windows from 1 s over {lim} nA: {sum(1 for x in allw if x[2]>=1 and x[0]>lim)} of {sum(1 for x in allw if x[2]>=1)}")
