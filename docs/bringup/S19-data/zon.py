# zon.py OUT.txt [low uV]: is the extra soak at switch-on from rest at 0 V, or from the low voltage itself? Relay open ('cal dead 1'),
# band off ('cal soak 0'), learning off. A: off (long) -> 2 V. B: 2 -> 0.5 V. C: 0.5 -> 2 V. D: off 40 s -> 2 V. 30 s each.
# Per phase: mean of the 0.1 s readings by time after the step, less the mean of its last 5 s.
import os,socket,time,sys,statistics as S
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import pspool
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def con(x,w=.3): pspool.con(x); time.sleep(w)
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S")+"  "+q("*IDN?")); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
W=[(0.2,0.5),(0.5,1),(1,2),(2,3),(3,5),(5,8),(8,12),(12,18),(18,25)]
def on():   # SCPI switch-on (sets the current limit too), then the relay open again
    sc.sendall(b"CURR 0.1\nVOLT 2\nOUTP ON\n"); pspool.con("k1 0")
def run(name,secs):
    t0=time.time(); r=[]
    while time.time()-t0<secs:
        v=q("MEAS?").split(",")
        if len(v)<3 or v[0].startswith("9.91"): continue
        t=time.time()-t0
        if t>1.5 and float(v[0])<0.3: P('OUTPUT NOT ON, stopped: '+','.join(v)); raise SystemExit(2)
        r.append((t,float(v[1])*1e9)); lg.write(f"{name} {t:.2f} {float(v[0]):.5f} {r[-1][1]:.1f}\n"); lg.flush()
    e=S.mean([i for t,i in r if t>=secs-5]); out=[]
    for a,b in W:
        x=[i for t,i in r if a<=t<b]; out.append(f"{S.mean(x)-e:+7.0f}" if x else "      .")
    P(f"{name:22} "+" ".join(out)+f" | last 5 s {e:+7.1f}")
try:
    LOW=sys.argv[2] if len(sys.argv)>2 else "0"; con("cal dead 1"); con("cal learn 0"); con("cal soak 0"); con("cal low "+LOW); con("k1 0"); P("cal low "+LOW)
    P("nA less the last 5 s, by s after the step:  "+" ".join(f"{a:g}-{b:g}" for a,b in W))
    on(); run("A off long -> 2 V",30)
    con("vout 0.5",0); run("B 2 -> 0.5 V",30)
    con("vout 2",0); run("C 0.5 -> 2 V",30)
    sc.sendall(b"OUTP OFF\n"); time.sleep(40)
    on(); run("D off 40 s -> 2 V",30)
finally:
    con("cal low 0"); con("cal soak 350 900"); con("cal dead 0"); con("cal learn 1")
    sc.sendall(b"OUTP OFF\nVOLT 0\n"); con("k1 0")
    time.sleep(.5); P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
