# zscen.py out.txt: only the Keithley on the posts, fixed 100 V range (10 MOhm, 100 nA/V, taken off in 'net'). Learn with K1 open at 1/5/12 V, then K1 closed, steps 1-5-12-5-1 V.
# Every MEAS? (0.1 s) written as it lands; 2 s means at 3-5, 8-10, 13-15 s of each closed dwell.
import socket,time,serial,sys,subprocess
PY=r"C:\Users\CIA\Documents\Lab Interface\.venv\Scripts\python.exe"; LD=r"C:\Users\CIA\Documents\Lab Interface"
def lab(*a):
    r=subprocess.run([PY,"tools/labctl.py",*a],cwd=LD,stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=25,creationflags=0x08000000); return (r.stdout+r.stderr).strip()
o=open(sys.argv[1],"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.05)
def con(x): sp.write((x+"\r").encode()); time.sleep(.3); sp.read(4000)
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0)
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
def run(name,secs):
    t0=time.time(); r=[]
    while time.time()-t0<secs:
        v=q("MEAS?").split(","); r.append((time.time()-t0,float(v[0]),float(v[1])*1e9)); o.write(f"{name} {r[-1][0]:.2f} {r[-1][1]:.5f} {r[-1][2]:.1f}\n")
    return r
def m(r,a,b): x=[z[2] for z in r if a<=z[0]<b]; return sum(x)/len(x) if x else float("nan")
try:
    lab("set","keithley_2000","autorange_dcv","false","--confirmed"); lab("set","keithley_2000","range_dcv","100","--confirmed")
    con("k1 0"); con("en lmr 1"); con("en cos 1")
    for v in [1,5,12,15]:
        con(f"vout {v}"); r=run(f"learn {v}",20); P(f"learn {v:5} V open: last 2 s {m(r,18,20):+7.1f} nA")
    con("vout 1"); time.sleep(6); con("k1 1")
    for v in [1,3,5,8,12,15,5,1]:
        con(f"vout {v}"); r=run(f"closed {v}",15); k=100.0*v
        P(f"closed {v:5} V net of 10 MOhm: 3-5 s {m(r,3,5)-k:+7.1f}  8-10 s {m(r,8,10)-k:+7.1f}  13-15 s {m(r,13,15)-k:+7.1f} nA")
finally:
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    lab("set","keithley_2000","autorange_dcv","true","--confirmed")
    P("fault "+q("SYST:FAUL?"))
