# zstill.py out.txt V: K1 open, 'cal dead 1', learning off, 0.1 s MEAS? rms for several 'cal still' nF values at one voltage
import socket,time,serial,sys,statistics as S
o=open(sys.argv[1],"w"); V=float(sys.argv[2])
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.05)
def con(x): sp.write((x+"\r").encode()); time.sleep(.3); return sp.read(4000).decode(errors="replace")
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0)
for k in range(17): P(f"cap {k}: "+" ".join(con(f"cal cap {k}").split())[:80])
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
try:
    con("cal learn 0"); con("cal dead 1"); con("k1 0"); con("en lmr 1"); time.sleep(1); con("en cos 1"); con(f"vout {V}"); time.sleep(25)
    for nf in [40000,0,20000,60000,80000,40000]:
        con(f"cal still {nf}"); time.sleep(1); x=[]; t0=time.time()
        while time.time()-t0<12:
            r=q("MEAS?").split(",")
            if len(r)>1: x.append(float(r[1])*1e9)
        P(f"{V} V still {nf:6d} nF: mean {S.mean(x):+7.1f}  sd {S.pstdev(x):6.1f}  n {len(x)}")
finally:
    con("cal still 40000"); con("cal dead 0"); con("cal learn 1")
    for c in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(c)
    P("fault "+q("SYST:FAUL?"))
