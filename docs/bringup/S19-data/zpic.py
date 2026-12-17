# zpic.py out.txt: pictures for the owner, relay open 22 s then closed 15 s at 1-15 V. Was zconv.py: does the live zero converge? 'cal dead 1' shows the relay-open reading. K1 open 60 s at 1 V and 5 V,
# 2 s means; then K1 closed 12 s at 5 V (Keithley fixed 100 V range, 100 nA/V taken off).
import socket,time,serial,sys,subprocess,statistics as S
o=open(sys.argv[1],"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
PY=r"C:\Users\CIA\Documents\Lab Interface\.venv\Scripts\python.exe"; LD=r"C:\Users\CIA\Documents\Lab Interface"
def lab(*a):
    r=subprocess.run([PY,"tools/labctl.py",*a],cwd=LD,stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=25,creationflags=0x08000000); return (r.stdout+r.stderr).strip()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.05)
def con(x): sp.write((x+"\r").encode()); time.sleep(.3); return sp.read(4000).decode(errors="replace")
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0)
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
def run(name,secs,off=0.0):
    t0=time.time(); r=[]; nxt=5
    while time.time()-t0<secs:
        v=q("MEAS?").split(","); t=time.time()-t0; r.append((t,float(v[1])*1e9-off)); o.write(f"{name} {t:.2f} {r[-1][1]:.1f}\n")
        if t>=nxt:
            x=[i for tt,i in r if nxt-5<=tt<nxt]; P(f"{name} {nxt:3} s: {S.mean(x):+7.1f} nA"); nxt+=5
    return r
try:
    lab("set","keithley_2000","autorange_dcv","false","--confirmed"); lab("set","keithley_2000","range_dcv","100","--confirmed")
    P(con("cal dead 1").strip().splitlines()[-1])
    con("k1 0"); con("en lmr 1"); con("en cos 1")
    for v in [1,3,5,8,12,15]:
        con(f"vout {v}"); run(f"open{v}",22); con("k1 1"); run(f"closed{v}",15,100.0*v); con("k1 0")
finally:
    con("cal dead 0")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?"))
