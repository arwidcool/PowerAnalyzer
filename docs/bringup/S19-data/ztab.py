# ztab.py out.txt "k,k,..." [settle s] [avg s] [first settle s] [c]: LOW zero table error at the fine points k, nothing on the posts.
# Relay open ('c' as 6th argument: closed), hidden reading shown ('cal dead 1'), zero learning off ('cal learn 0').
# With the learned zero at 0 since the restart the reading IS the table error. Per point: settle, then the mean of avg seconds.
# Network console (TCP 5024) + SCPI (5025). Every MEAS? (SENS:APER 0.1) to out.log. Nothing is changed in the table.
import socket,time,sys,statistics as S
ks=[int(x) for x in sys.argv[2].split(",")]; settle=float(sys.argv[3]) if len(sys.argv)>3 else 15.0
avg=float(sys.argv[4]) if len(sys.argv)>4 else 10.0; first=float(sys.argv[5]) if len(sys.argv)>5 else settle
closed=len(sys.argv)>6 and sys.argv[6]=="c"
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
P(con("cal learn 0"))
a=con("cal show",.6); z=con("cal show zl",.6); P("auto-zero:"+word(a,"auto-zero:",3)+" | live low "+word(z,"live low")+" | "+con("acq status",.5)[:150])
ax={}
for k in ks:
    r=con(f"cal zf {k} 0",.4); ax[k]=int(word(r,"nA at"))
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
T0=time.time()
try:
    con("cal dead 1"); con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6)
    for n,k in enumerate(ks):
        mv=ax[k]; con(f"vout {mv/1000:.3f}")
        if closed and n==0: time.sleep(.5); P("k1: "+con("k1 1")[-40:])
        w=first if n==0 else settle; t0=time.time(); r=[]
        while time.time()-t0<w+avg:
            v=q("MEAS?").split(",")
            if len(v)<3 or v[0].startswith("9.91E+37"): P("MEAS? gave "+",".join(v)); time.sleep(.2); continue
            t=time.time()-t0; r.append((t,float(v[0]),float(v[1])*1e9)); lg.write(f"{time.time()-T0:.2f} {k} {t:.2f} {r[-1][1]:.5f} {r[-1][2]:.1f}\n"); lg.flush()
        x=[i for t,_,i in r if t>=w]; e=[i for t,_,i in r if w-5<=t<w]; h=len(x)//2
        if len(x)<4: P(f"k {k}: too few readings ({len(x)})"); break
        P(f"k {k:2} {mv:5} mV: T {S.mean(x):+7.1f} nA  sd {S.pstdev(x):5.1f}  n {len(x):3}  halves {S.mean(x[:h]):+6.1f} {S.mean(x[h:]):+6.1f}  5 s before {S.mean(e) if e else 0:+6.1f}  out {S.mean([u for t,u,_ in r if t>=w])*1000:9.2f} mV  at {time.time()-T0:5.0f} s")
        f=q("SYST:FAUL?")
        if not f.startswith("0"): P("FAULT, readings from here invalid: "+f); break
    P(con("cal terms")[:200])
finally:
    for x in ["vout 0","en cos 0","en lmr 0","k1 0","cal dead 0","cal learn 1"]: con(x)
    z=con("cal show zl",.6); P("live low "+word(z,"live low")+" | "+con("acq status",.5)[:150])
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
