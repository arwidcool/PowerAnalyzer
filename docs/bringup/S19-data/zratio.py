# zratio.py out.txt "V:s,V:s,..." [pre console cmds ;-separated]: relay closed, nothing on the posts. Walks the voltages with the
# given dwell, logs every MEAS? (SENS:APER 0.1) and the capacitor model's own terms ('cal terms', once a second) to out.log.
# Per step: the reading by time after the step against the last 5 s of the dwell, the model's soak current (back) in the
# same windows, and the ratio reading / soak (the share of the soak the model misses). Changes no table.
import socket,time,sys,re,statistics as S
seq=[(float(a.split(":")[0]),float(a.split(":")[1])) for a in sys.argv[2].split(",")]
pre=[c for c in (sys.argv[3].split(";") if len(sys.argv)>3 else []) if c.strip()]
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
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
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S")+"  "+con("acq status",.5)[:90])
for c in pre: P("pre: "+con(c.strip(),.5)[-90:])
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
T0=time.time(); rx=re.compile(r"cap: na (-?\d+)\s+model (-?\d+)\s+dut (-?\d+)\s+allow (-?\d+)\s+busy (\d).*?back (-?\d+)(?:\s+slow (-?\d+)\s+band (-?\d+)\s+dev (-?\d+)\s+base (-?\d+))?")
res=[]
try:
    con("k1 1"); con("en lmr 1",1.0); con("en cos 1",.6)
    cs.settimeout(0.0); buf=b""; prev=None
    for n,(v,dw) in enumerate(seq):
        cs.setblocking(True); cs.settimeout(.05); con(f"vout {v:.3f}",.05); cs.settimeout(0.0)
        t0=time.time(); rd=[]; bk=[]; nxt=0.0
        while time.time()-t0<dw:
            t=time.time()-t0
            if t>=nxt:
                nxt+=1.0
                try: cs.sendall(b"cal terms\r")
                except Exception: pass
            m=q("MEAS?").split(",")
            try: buf+=cs.recv(8192)
            except Exception: pass
            while b"\n" in buf:
                ln,buf=buf.split(b"\n",1); g=rx.search(ln.decode("ascii","replace"))
                if g:
                    tb=time.time()-t0; bk.append((tb,)+tuple(int(x) if x is not None else 0 for x in g.groups()))
                    lg.write(f"T {time.time()-T0:.2f} {v:g} {tb:.2f} "+" ".join(str(x) for x in bk[-1][1:])+"\n")
            if len(m)<3 or m[0].startswith("9.91E+37"): P("MEAS? gave "+",".join(m)); time.sleep(.2); continue
            t=time.time()-t0; rd.append((t,float(m[0]),float(m[1])*1e9)); lg.write(f"M {time.time()-T0:.2f} {v:g} {t:.2f} {rd[-1][1]:.5f} {rd[-1][2]:.1f}\n"); lg.flush()
        res.append((prev,v,dw,rd,bk)); prev=v
        f=q("SYST:FAUL?")
        if not f.startswith("0"): P("FAULT, readings from here invalid: "+f); break
finally:
    cs.setblocking(True); cs.settimeout(.05)
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
W=[(1,2),(2,3),(3,5),(5,7),(7,10),(10,15),(15,20),(20,25),(25,30),(30,40)]
def mean(xs): return S.mean(xs) if xs else float("nan")
P("step        dwell | reading minus its last 5 s, nA, by seconds after the step")
P("                  | "+" ".join(f"{a:>3}-{b:<3}" for a,b in W)+" | last5 nA")
for pv,v,dw,rd,bk in res:
    last=mean([i for t,_,i in rd if t>=dw-5]); lb=mean([b[6] for b in bk if b[0]>=dw-5])
    P(f"{'on' if pv is None else format(pv,'g'):>4}>{v:<5g} {dw:4.0f} s | "+" ".join((f"{mean([i for t,_,i in rd if a<=t<b])-last:+7.0f}" if b<=dw-5 else "      .") for a,b in W)+f" | {last:+7.1f}")
    P(f"   model soak      | "+" ".join((f"{mean([x[6] for x in bk if a<=x[0]<b])-lb:+7.0f}" if b<=dw-5 and [x for x in bk if a<=x[0]<b] else "      .") for a,b in W)+f" | {lb:+7.1f}")
