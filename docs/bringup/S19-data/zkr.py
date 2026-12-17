# zkr.py out.txt: K1 closed, nothing on the posts but the Keithley in DCV. Keithley range 10 V (>10 GOhm) against 100 V (10 MOhm)
# at 1, 3, 5, 8 V: what the posts draw with and without the Keithley's 10 MOhm. Shown current includes -96.9 nA/V (post term).
import socket,time,serial,sys,subprocess,statistics as S
o=open(sys.argv[1],"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
PY=r"C:\Users\CIA\Documents\Lab Interface\.venv\Scripts\python.exe"; LD=r"C:\Users\CIA\Documents\Lab Interface"
def lab(*a):
    r=subprocess.run([PY,"tools/labctl.py",*a],cwd=LD,stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=25,creationflags=0x08000000); return (r.stdout+r.stderr).strip()
K="keithley_2000"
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
    P("autorange off "+lab("set",K,"autorange_dcv","false","--confirmed")[-20:])
    con("k1 0"); con("en lmr 1"); con("en cos 1")
    for v in [1,3,5,8]:
        con(f"vout {v}"); con("k1 0"); run(f"learn{v}",20); con("k1 1")
        for rg in ["10","100","10","100"]:
            lab("set",K,"range_dcv",rg,"--confirmed"); r=run(f"{v}V r{rg}",8); x=[i for t,i in r if t>=3]
            P(f"{v} V Keithley {rg:>3} V range: shown {S.mean(x):+7.1f} nA (rms {S.pstdev(x):4.1f}), Keithley {lab('get',K,'fetch')[-12:]}")
finally:
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    lab("set",K,"autorange_dcv","true","--confirmed")
    P("fault "+q("SYST:FAUL?"))
