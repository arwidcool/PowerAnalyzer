# zscpi.py out.txt V:secs,... [window s, default 5]: SCPI only (the USB console port was gone 12-18, the live page holds the network console).
# OUTP ON closes K1: nothing on the posts, normal shown reading, MEAS? with SENS:APER 0.1, every reading to out.log,
# 2 s means and the settled mean (last 5 s of each dwell) to out.txt. No cal command is sent: tables and live zero as they are.
import socket,time,sys,statistics as S
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
SEQ=[(float(a),float(b)) for a,b in (x.split(':') for x in sys.argv[2].split(','))]
WIN=float(sys.argv[3]) if len(sys.argv)>3 else 5.0
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def w(x): sc.sendall((x+"\n").encode()); time.sleep(.2)
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+q("*IDN?"))
try:
    for x in ["CURR 0.1","VOLT 0","OUTP ON"]: w(x)
    time.sleep(1.5); w("OUTP OFF"); time.sleep(.5); w("SENS:APER 0.1")
    w(f"VOLT {SEQ[0][0]}"); w("OUTP ON"); time.sleep(1); P("OUTP? "+q("OUTP?")); T0=time.time()
    for V,SECS in SEQ:
        w(f"VOLT {V}"); t0=time.time(); nxt=2; x=[]; al=[]
        while time.time()-t0<SECS:
            r=q("MEAS?").split(",")
            if len(r)<3 or r[0].startswith("9.91E+37"): P("MEAS? gave "+",".join(r)); time.sleep(.2); continue
            t=time.time()-t0; i=float(r[1])*1e9; x.append(i); al.append((t,i)); lg.write(f"{time.time()-T0:.2f} {V} {t:.2f} {float(r[0]):.5f} {i:.1f}\n"); lg.flush()
            if t>=nxt and SECS>=10: P(f"{V} V {nxt:4} s: {S.mean(x):+7.1f} nA"); x=[]; nxt+=2
        e=[i for t,i in al if t>=SECS-WIN]
        P(f"SETTLED {V} V: {S.mean(e):+7.1f} nA  sd {S.pstdev(e):.1f}  n {len(e)}  ({SECS-WIN:.1f}-{SECS:.1f} s)")
        f=q("SYST:FAUL?")
        if not f.startswith("0"): P("FAULT, readings after here invalid: "+f); break
finally:
    for x in ["OUTP OFF","VOLT 0"]: w(x)
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?"))
