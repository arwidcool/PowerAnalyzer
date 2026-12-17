# zdrift.py out.txt v secs: K1 open, 'cal dead 1', one voltage held, 2 s means of MEAS? (does the zero drift?)
import socket,time,serial,sys,statistics as S
o=open(sys.argv[1],"w"); V=float(sys.argv[2]); SECS=float(sys.argv[3])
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
try:
    con("cal dead 1"); con("k1 0"); con("en lmr 1"); time.sleep(1); con("en cos 1"); con(f"vout {V}")
    t0=time.time(); nxt=2; x=[]
    while time.time()-t0<SECS:
        x.append(float(q("MEAS?").split(",")[1])*1e9)
        if time.time()-t0>=nxt: P(f"{V} V {nxt:4} s: {S.mean(x):+7.1f} nA"); x=[]; nxt+=2
finally:
    con("cal dead 0")
    for c in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(c)
    P("fault "+q("SYST:FAUL?"))
