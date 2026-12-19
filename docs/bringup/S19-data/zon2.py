# zon2.py OUT.txt: the band at switch-on. Relay open ('cal dead 1'), band on, learning off: off -> 2 V, the model's state
# lines ('cal show zl': cap / soak) every 0.35 s for 6 s, then at 10 and 20 s.
import os,socket,time,sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import pspool
o=open(sys.argv[1],"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def con(x,w=.3): pspool.con(x); time.sleep(w)
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S"))
try:
    con("cal dead 1"); con("cal learn 0"); con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6)
    t0=time.time(); pspool.con("vout 2"); marks=[.2+.35*i for i in range(17)]+[10,20]
    for m in marks:
        while time.time()-t0<m: time.sleep(.01)
        pspool.con(sys.argv[2] if len(sys.argv)>2 else "cal show zl")
    time.sleep(1.5)
    for t,x in pspool.conlines(t0-0.2):
        if "cap:" in x or "soak up" in x: P(f"{t-t0:6.2f} {x.strip()[:230]}")
finally:
    con("cal dead 0"); con("cal learn 1")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    time.sleep(.5); P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
