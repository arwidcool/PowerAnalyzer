# zlive.py out.txt: live zero check, nothing on the posts. Every MEAS? (0.1 s aperture) logged; 2 s means per phase.
import socket,time,serial,sys
o=open(sys.argv[1],"w")
def P(*a):
    s=" ".join(str(x) for x in a); print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.05)
def con(x): sp.write((x+"\r").encode()); time.sleep(.3); sp.read(4000)
def conr(x):
    sp.read(100000); sp.write((x+"\r").encode()); time.sleep(1.2); return sp.read(200000).decode(errors="replace")
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5)
sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
def phase(name,secs):
    t0=time.time(); r=[]
    while time.time()-t0<secs:
        v=q("MEAS?").split(","); a=float(v[1])*1e9; r.append((time.time()-t0,float(v[0]),a)); o.write(f"{name} {r[-1][0]:.2f} {r[-1][1]:.5f} {a:.1f}\n")
    tail=[x[2] for x in r if x[0]>secs-2]; allv=[x[2] for x in r]
    P(f"{name:28} V {r[-1][1]:.4f}  last 2 s {sum(tail)/len(tail):+8.1f} nA  min {min(allv):+8.1f} max {max(allv):+8.1f}  n {len(r)}")
try:
    con("k1 0"); con("en lmr 1"); con("en cos 1")
    for v in [1,5,12]:
        con(f"vout {v}"); phase(f"{v} V relay open, learning",40)
        t=conr("cal show zl"); o.write(t); P([l for l in t.splitlines() if "learned" in l])
        con("k1 1"); phase(f"{v} V relay CLOSED",20)
        con("k1 0"); phase(f"{v} V relay open again",4)
finally:
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault",q("SYST:FAUL?"))
