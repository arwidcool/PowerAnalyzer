# zcap.py out.txt: "cal terms" terms and MEAS? every 2 s, K1 open 24 s / closed 16 s / open 10 s at 5 V (Keithley 100 V range)
import socket,time,serial,sys,subprocess
o=open(sys.argv[1],"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
PY=r"C:\Users\CIA\Documents\Lab Interface\.venv\Scripts\python.exe"; LD=r"C:\Users\CIA\Documents\Lab Interface"
def lab(*a): subprocess.run([PY,"tools/labctl.py",*a],cwd=LD,stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=25,creationflags=0x08000000)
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
    t0=time.time()
    while time.time()-t0<secs:
        m=float(q("MEAS?").split(",")[1])*1e9; c=[l for l in con("cal terms").splitlines() if "cap:" in l]
        P(f"{name} {time.time()-t0:5.1f} meas {m:+8.1f} | {c[0].strip() if c else '?'}"); time.sleep(1.4)
try:
    lab("set","keithley_2000","autorange_dcv","false","--confirmed"); lab("set","keithley_2000","range_dcv","100","--confirmed")
    con("cal dead 1"); con("k1 0"); con("en lmr 1"); time.sleep(1); con("en cos 1"); con("vout 5")
    run("open",24); con("k1 1"); run("closed",16); con("k1 0"); run("open2",10)
finally:
    con("cal dead 0")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?"))
