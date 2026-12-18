# zpic3.py out.txt V,V,... open_s closed_s [learn0] [first=<s>]: (first: open time at the first voltage, a big step from 0 V)
# zpic2.py over the network console (TCP 5024, the USB console was gone 12-18).
# Nothing on the posts. Per voltage: relay open open_s ('cal dead 1' shows the hidden reading, live zero learning on unless learn0),
# then relay closed closed_s. Every MEAS? (SENS:APER 0.1) to out.log, 5 s means and the settled means (last 5 s) to out.txt.
import socket,time,sys,statistics as S
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
VS=[float(x) for x in sys.argv[2].split(",")]; TO=float(sys.argv[3]); TC=float(sys.argv[4]); LEARN="learn0" not in sys.argv
FIRST=[float(a[6:]) for a in sys.argv if a.startswith("first=")]
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
cs=socket.create_connection(("192.168.0.104",5024),3); cs.settimeout(.05)
def con(x,w=.3):
    cs.sendall((x+"\r").encode()); b=b""; t=time.time()
    while time.time()-t<w:
        try: b+=cs.recv(4096)
        except socket.timeout: pass
    return " ".join(b.decode("ascii","replace").split())
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0)
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
T0=time.time(); bad=[False]; res=[]
def run(name,secs):
    t0=time.time(); r=[]; nxt=5
    while time.time()-t0<secs:
        v=q("MEAS?").split(",")
        if len(v)<3 or v[0].startswith("9.91E+37"): P("MEAS? gave "+",".join(v)); time.sleep(.2); continue
        t=time.time()-t0; r.append((t,float(v[1])*1e9)); lg.write(f"{time.time()-T0:.2f} {name} {t:.2f} {float(v[0]):.5f} {r[-1][1]:.1f}\n"); lg.flush()
        if t>=nxt:
            x=[i for tt,i in r if nxt-5<=tt<nxt]; P(f"{name} {nxt:3} s: {S.mean(x):+7.1f} nA"); nxt+=5
    f=q("SYST:FAUL?")
    if not f.startswith("0"): P("FAULT, readings from here invalid: "+f); bad[0]=True
    e=[i for tt,i in r if tt>=secs-5]; return S.mean(e),S.pstdev(e)
try:
    P(con("cal dead 1")); P(con(f"cal learn {1 if LEARN else 0}"))
    con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6)
    for v in VS:
        con(f"vout {v:g}"); a=run(f"open{v:g}",FIRST[0] if FIRST and v==VS[0] else TO)
        if bad[0]: break
        zl=con("cal show zl",.5); i=zl.find("live low"); live=zl[i+9:].split()[0] if i>=0 else "?"   # the learned zero at the end of the open time
        P("k1: "+con("k1 1")[-40:]); b=run(f"closed{v:g}",TC); con("k1 0")
        P(f"SETTLED {v:g} V: open {a[0]:+7.1f} (sd {a[1]:.1f})  closed {b[0]:+7.1f} (sd {b[1]:.1f}) nA  live {live}  [last 5 s of {TO:g} s open, {TC:g} s closed]"); res.append((v,a[0],b[0]))
        if bad[0]: break
finally:
    con("cal dead 0"); con("cal learn 1")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?"))
