# LOW against MID at the same voltage, relay open, learning off: is the extra current real?
import socket,time,statistics as S
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
cs=socket.create_connection(("192.168.0.104",5024),3); cs.settimeout(.05)
def con(x,w=.3):
    cs.sendall((x+"\r").encode()); b=b""; t=time.time()
    while time.time()-t<w:
        try: b+=cs.recv(4096)
        except socket.timeout: pass
    return " ".join(b.decode("ascii","replace").split())
def P(s): print(s,flush=True)
f=q("SYST:FAUL?"); P("faults before: "+f)
if not f.startswith("0"): raise SystemExit(1)
a=con("cal show",.6); i=a.find("auto-zero:"); P(a[i:i+110])
def mean(secs):
    t=time.time(); r=[]; v=[]
    while time.time()-t<secs:
        x=q("MEAS?").split(",")
        if len(x)>=3 and not x[0].startswith("9.91"): v.append(float(x[0])); r.append(float(x[1])*1e9)
    return S.mean(v),S.mean(r),S.pstdev(r),len(r)
try:
    con("cal learn 0")
    for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
    time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
    con("cal dead 1"); con("k1 0"); P("  "+con("en lmr 1",1.0)[-60:]); P("  "+con("en cos 1",.6)[-60:])
    for V in (2.0,2.8,3.0):
        con(f"vout {V}"); time.sleep(6)
        v,i,sd,n=mean(3); P(f"{V} V LOW : {v*1000:9.2f} mV {i:+10.1f} nA sd {sd:.1f} n {n}")
        P("  "+con("range mid",.4)[-70:]); time.sleep(2.5)
        v,i,sd,n=mean(3); P(f"{V} V MID : {v*1000:9.2f} mV {i:+10.1f} nA sd {sd:.1f} n {n}")
        P("  "+con("range auto",.4)[-70:]); time.sleep(2.5)
        v,i,sd,n=mean(2); P(f"{V} V LOW2: {v*1000:9.2f} mV {i:+10.1f} nA sd {sd:.1f} n {n}")
    P(con("cal show zl",.8)[:230])
finally:
    for x in ["range auto","vout 0","en cos 0","en lmr 0","k1 0","cal dead 0","cal learn 1"]: con(x)
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?"))
