# zsoak.py out.txt "V:s,V:s,..." : SCPI only (port 5025), so the live page can stay up. Relay closed (OUTP ON), nothing on the
# posts. Walks the voltages with the given dwell and logs every MEAS? (SENS:APER 0.1) to out.log.
# Per step: the mean reading by seconds after the step (nA), its last 5 s, and the worst 1 s mean from 1 s on.
# Changes no table. Ends with the output off.
import socket,time,sys,statistics as S
seq=[(float(a.split(":")[0]),float(a.split(":")[1])) for a in sys.argv[2].split(",")]
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def w(x): sc.sendall((x+"\n").encode()); time.sleep(.15)
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S")+"  "+q("*IDN?")[:70])
w("SENS:APER 0.1"); w("CURR 0.1"); w(f"VOLT {seq[0][0]:.3f}")
T0=time.time(); res=[]; prev=None
try:
    w("OUTP ON")
    for n,(v,dw) in enumerate(seq):
        if n: sc.sendall(f"VOLT {v:.3f}\n".encode())
        t0=time.time(); rd=[]
        while time.time()-t0<dw:
            m=q("MEAS?").split(",")
            if len(m)<3 or m[0].startswith("9.91E+37"): P("MEAS? gave "+",".join(m)); time.sleep(.2); continue
            t=time.time()-t0; rd.append((t,float(m[0]),float(m[1])*1e9)); lg.write(f"{time.time()-T0:.2f} {v:g} {t:.2f} {rd[-1][1]:.5f} {rd[-1][2]:.1f}\n"); lg.flush()
        res.append((prev,v,dw,rd)); prev=v
        f=q("SYST:FAUL?")
        if not f.startswith("0"): P("FAULT, readings from here invalid: "+f); break
finally:
    w("OUTP OFF"); w("VOLT 0")
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
W=[(1,2),(2,3),(3,5),(5,7),(7,10),(10,15),(15,20),(20,25),(25,30),(30,40)]
def mean(xs): return S.mean(xs) if xs else float("nan")
P("step        dwell | mean reading, nA, by seconds after the step                                      | last 5 s | worst 1 s mean from 1 s (at s) | sd of 0.1 s readings, last 5 s")
P("                  | "+" ".join(f"{a:>3}-{b:<3}" for a,b in W))
for pv,v,dw,rd in res:
    last=[i for t,_,i in rd if t>=dw-5]
    sec={}
    for t,_,i in rd:
        if t>=1: sec.setdefault(int(t),[]).append(i)
    ws=max(((abs(mean(x)),mean(x),k) for k,x in sec.items() if len(x)>=3),default=(0,0,0))
    P(f"{'on' if pv is None else format(pv,'g'):>4}>{v:<5g} {dw:4.0f} s | "+" ".join((f"{mean([i for t,_,i in rd if a<=t<b]):+7.0f}" if a<dw and [1 for t,_,i in rd if a<=t<b] else "      .") for a,b in W)+f" | {mean(last):+7.1f} | {ws[1]:+8.1f} at {ws[2]:2d} s | {S.pstdev(last) if len(last)>1 else 0:5.1f}")
