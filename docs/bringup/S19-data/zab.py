# zab.py out.txt: nothing on the posts but the Keithley (DCV). K1 closed, still term on/off in 10 s blocks at 1 and 5 V.
import socket,time,serial,sys,statistics as S
o=open(sys.argv[1],"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.05)
def con(x): sp.write((x+"\r").encode()); time.sleep(.3); return sp.read(4000).decode(errors="replace")
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0)
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
def run(name,secs):
    t0=time.time(); r=[]
    while time.time()-t0<secs:
        v=q("MEAS?").split(","); r.append((time.time()-t0,float(v[1])*1e9)); o.write(f"{name} {r[-1][0]:.2f} {r[-1][1]:.1f}\n"); o.flush()
    return r
try:
    con("k1 0"); con("en lmr 1"); con("en cos 1")
    for v in [1,5]:
        con(f"vout {v}"); con("k1 0"); run(f"learn{v}",25); con("k1 1"); run(f"settle{v}",10)
        for b in range(6):
            nf=40000 if b%2==0 else 0
            P(con(f"cal still {nf}").strip().splitlines()[-1] if nf>=0 else "")
            r=run(f"{v}V still{nf}",10); x=[i for t,i in r if t>=2]
            d=[x[k+1]-x[k] for k in range(len(x)-1)]
            P(f"{v} V still {nf:5}: mean {S.mean(x):+7.1f} rms {S.pstdev(x):5.1f} step-rms {S.pstdev(d):5.1f} nA")
finally:
    con("cal still 40000")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?"))
