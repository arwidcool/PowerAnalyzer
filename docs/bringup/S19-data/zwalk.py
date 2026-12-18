# zwalk.py out.txt "V,V,..." [open s] [settle s] [avg s]: normal operation, nothing on the posts, zero learning ON.
# Output on with the relay open at the first voltage for 'open' seconds (the zero learns; 'cal dead 1' shows the hidden reading),
# then K1 closed and the voltages walked with the relay closed: settle, then the mean of avg seconds.
# Network console (TCP 5024) + SCPI (5025). Every MEAS? (SENS:APER 0.1) to out.log. Nothing is changed in the tables.
import socket,time,sys,statistics as S
vs=[float(x) for x in sys.argv[2].split(",")]
topen=float(sys.argv[3]) if len(sys.argv)>3 else 40.0; settle=float(sys.argv[4]) if len(sys.argv)>4 else 13.0
avg=float(sys.argv[5]) if len(sys.argv)>5 else 8.0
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
def word(s,key,n=1):
    i=s.find(key); return " ".join(s[i+len(key):].split()[:n]) if i>=0 else "?"
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S"))
P(con("cal learn 1"))
a=con("cal show",.6); z=con("cal show zl",.6); P("auto-zero:"+word(a,"auto-zero:",3)+" | live low "+word(z,"live low")+" | "+con("acq status",.5)[:110])
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
T0=time.time()
def rd(k,w,a):
    t0=time.time(); r=[]
    while time.time()-t0<w+a:
        v=q("MEAS?").split(",")
        if len(v)<3 or v[0].startswith("9.91E+37"): P("MEAS? gave "+",".join(v)); time.sleep(.2); continue
        t=time.time()-t0; r.append((t,float(v[0]),float(v[1])*1e9)); lg.write(f"{time.time()-T0:.2f} {k} {t:.2f} {r[-1][1]:.5f} {r[-1][2]:.1f}\n"); lg.flush()
    return r
try:
    con("cal dead 1"); con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6)
    con(f"vout {vs[0]:.3f}")
    r=rd("open",topen-10,10); x=[i for t,_,i in r if t>=topen-10]; e=[i for t,_,i in r if t<5]
    z=con("cal show zl",.6)
    P(f"open   {vs[0]:6.3f} V {topen:.0f} s: first 5 s {S.mean(e):+7.1f} nA, last 10 s {S.mean(x):+7.1f} nA sd {S.pstdev(x):5.1f} | live low {word(z,'live low')}")
    P("k1: "+con("k1 1")[-40:])
    for n,v in enumerate(vs):
        if n: con(f"vout {v:.3f}")
        r=rd(f"{v:g}",settle,avg); x=[i for t,_,i in r if t>=settle]; h=len(x)//2
        e=[i for t,_,i in r if settle-5<=t<settle]
        if len(x)<4: P(f"{v} V: too few readings ({len(x)})"); break
        P(f"closed {v:6.3f} V: {S.mean(x):+7.1f} nA  sd {S.pstdev(x):5.1f}  n {len(x):3}  halves {S.mean(x[:h]):+6.1f} {S.mean(x[h:]):+6.1f}  5 s before {S.mean(e) if e else 0:+6.1f}  out {S.mean([u for t,u,_ in r if t>=settle])*1000:9.2f} mV  at {time.time()-T0:5.0f} s")
        f=q("SYST:FAUL?")
        if not f.startswith("0"): P("FAULT, readings from here invalid: "+f); break
    z=con("cal show zl",.6); P("live low "+word(z,"live low")+" | "+con("cal terms")[:160])
finally:
    for x in ["vout 0","en cos 0","en lmr 0","k1 0","cal dead 0","cal learn 1"]: con(x)
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
