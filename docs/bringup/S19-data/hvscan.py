# board current at fixed voltages, relay closed then open, no Keithley: hvscan.py v1 v2 ...
import sys,socket,time,serial,numpy as np,os
V=[float(x) for x in sys.argv[1:]]; ONLY=os.environ.get("ONLY","")
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
c=lambda x:s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.2)
def con(x,w=.4): sp.reset_input_buffer(); sp.write((x+"\r").encode()); time.sleep(w); return " ".join(sp.read(3000).decode("utf-8","replace").split())
def run(tag):
    for v in V:
        (sp.write(f"vout {v}\r".encode()) if tag=="open" else c(f"VOLT {v}")); time.sleep(float(os.environ.get("SETTLE","3"))); B=[]
        t=time.time()
        while time.time()-t<float(os.environ.get("MEAS","2")): r=q("MEAS?").split(","); B.append((float(r[0]),float(r[1])*1e6))
        b=np.array(B); rg=con("range",.3)[-50:]
        print(f"{tag:6} {v:6.3f} V: {b[:,1].mean():+8.2f} uA sd {b[:,1].std():.2f}, OUT+ {b[:,0].mean():.4f} | {rg}",flush=True)
try:
    c("CURR 0.1"); c("VOLT 0"); c("SENS:APER 0.1"); c("OUTP ON")
    if ONLY!="open": run("closed")
    c("VOLT 0"); time.sleep(1); c("OUTP OFF"); time.sleep(1)
    for x,w in (("k1 0",.3),("en lmr 1",.8),("en cos 1",1.3)): con(x,w)
    run("open")
finally:
    for x in ("vout 0","en cos 0","en lmr 0"): con(x,.4)
    c("OUTP OFF"); c("VOLT 0"); print("fault",q("SYST:FAUL?"))
