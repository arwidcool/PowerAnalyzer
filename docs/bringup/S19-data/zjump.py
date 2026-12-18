# zjump.py out.txt N [V] [act]: does the LOW zero level repeat from one output start to the next? Network console + SCPI.
# N times: output on at V (default 1) with the relay open, learning off, hidden reading shown; mean of MEAS? from 6 to 10 s; output off 4 s.
# act (optional, done before every 2nd start): scpi = SCPI OUTP ON / OFF at 0 V; acq = raw stream ACQ ON 1 s / OFF on port 5026.
import socket,time,sys,statistics as S
o=open(sys.argv[1],"w"); N=int(sys.argv[2]); V=sys.argv[3] if len(sys.argv)>3 else "1"; ACT=sys.argv[4] if len(sys.argv)>4 else ""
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
P("faults before: "+f0); sc.sendall(b"CURR 0.1\n"); time.sleep(.2); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
try:
    con("cal dead 1"); con("cal learn 0"); zl=con("cal show zl",.5); i=zl.find("live low"); P("live zero "+(zl[i+9:].split()[0] if i>=0 else "?")+", learning off")
    for k in range(N):
        act=""
        if ACT and k%2==1:
            act=ACT
            if ACT=="scpi":
                for x in ["VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
                time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(1.5)
            if ACT=="acq":
                a=socket.create_connection(("192.168.0.104",5026),3); a.settimeout(.5); sc.sendall(b"ACQ ON\n"); t=time.time(); n=0
                while time.time()-t<1.0:
                    try: n+=len(a.recv(65536))
                    except socket.timeout: pass
                sc.sendall(b"ACQ OFF\n"); time.sleep(.5); a.close(); act+=f" {n} bytes"; time.sleep(1.0)
        con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6); con(f"vout {V}"); t0=time.time(); r=[]
        while time.time()-t0<10:
            v=q("MEAS?").split(",")
            if len(v)>=3 and not v[0].startswith("9.91E+37") and time.time()-t0>=6: r.append(float(v[1])*1e9)
        f=q("SYST:FAUL?")
        P(f"start {k+1}: {S.mean(r) if r else float('nan'):+8.1f} nA (sd {S.pstdev(r) if r else 0:.1f}, n {len(r)}) {act} {'' if f.startswith('0') else 'FAULT '+f}")
        for x in ["vout 0","en cos 0","en lmr 0"]: con(x)
        if not f.startswith("0"): break
        time.sleep(4)
finally:
    con("cal dead 0"); con("cal learn 1")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?"))
