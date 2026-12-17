# zfcal.py out.txt [low] [dry]: dry = read only, no zf change; low = 0.5-5.0 V (skips the 3.29 V band, keeps the rest); LOW fine zero at the table points 5.5-15.2 V. K1 open, 'cal dead 1' shows the board's own draw left over;
# per point: step up, 6 s settle, 6 s of 0.1 s MEAS?, 'cal zf k <mean>'. Learning is off in a 12 s dwell (hold 20 s). Not saved.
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
PTS=[(1,0.5),(2,1.0),(3,1.5),(4,2.0),(5,2.4),(6,2.5),(7,2.6),(8,2.7),(9,2.8),(10,2.9),(11,3.0),(12,3.1),(13,3.2),(14,3.25),(23,3.35),(24,3.4),(25,3.6),(26,4.0),(27,4.5),(28,4.8),(29,5.0)] if "low" in sys.argv else [(30,5.5),(31,6.0),(32,6.5),(33,7.0),(34,7.5),(35,8.0),(36,8.5),(37,9.0),(38,9.5),(39,10.0),(40,10.5),(41,11.0),(42,11.5),(43,12.0),(44,12.5),(45,13.0),(46,13.5),(47,14.0),(48,14.5),(49,15.0),(50,15.2)]
try:
    None if ("low" in sys.argv or "dry" in sys.argv) else P(con("cal zf clear").strip().splitlines()[-2]); con("cal dead 1"); con("k1 0"); con("en lmr 1"); time.sleep(1); con("en cos 1"); con("vout 0.2" if "low" in sys.argv else "vout 5"); time.sleep(4)
    for k,v in PTS:
        con(f"vout {v}"); time.sleep(6); x=[]; t0=time.time()
        while time.time()-t0<6: x.append(float(q("MEAS?").split(",")[1])*1e9)
        m=S.mean(x); r=["dry",""] if "dry" in sys.argv else con(f"cal zf {k} {round(m)}").strip().splitlines()
        P(f"{v:5.1f} V  mean {m:+7.1f}  sd {S.pstdev(x):5.1f}  n {len(x)}  | {r[-2].strip() if len(r)>1 else '?'}")
finally:
    con("cal dead 0")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?"))
