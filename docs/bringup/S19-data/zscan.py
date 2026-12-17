# zero in every state, nothing on the posts: zscan.py  (env MEAS seconds per point, SETTLE seconds)
import socket,time,serial,os,numpy as np
M=float(os.environ.get("MEAS","2")); S=float(os.environ.get("SETTLE","5"))
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
c=lambda x:s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.2)
def con(x,w=.4): sp.reset_input_buffer(); sp.write((x+"\r").encode()); time.sleep(w); return sp.read(3000)
W=[]
def rd(tag):
    time.sleep(S); B=[]; t=time.time()
    while time.time()-t<M: r=q("MEAS?").split(","); B.append((float(r[0]),float(r[1])*1e9))
    b=np.array(B); m=b[:,1].mean(); W.append((abs(m),tag))
    print(f"{tag:28} {m:+9.1f} nA  sd {b[:,1].std():6.1f}  OUT+ {b[:,0].mean():8.4f}",flush=True)
UP=[0.5,1,2,3,3.3,4,5,7,9,11,13,15,15.2]; DN=UP[::-1][1:]
try:
    c("SENS:APER 0.1")
    for x in ("k1 0","en cos 0","en lmr 0"): con(x)
    rd("Z1 all off")
    con("en lmr 1",.8); rd("Z2 buck on")
    con("en cos 1",1.3)
    for v in UP+DN: con(f"vout {v}",.2); rd(f"Z3 open {v}")
    con("vout 0",.5); con("en cos 0"); con("en lmr 0")
    c("CURR 0.1"); c("VOLT 0.5"); c("OUTP ON"); time.sleep(2)
    for v in UP+DN: c(f"VOLT {v}"); rd(f"Z4 closed {v}")
    for v in (1,5,15):
        c(f"VOLT {v}"); rd(f"Z6 closed {v}"); con("k1 0",.5); rd(f"Z6 open {v}"); con("k1 1",.5); rd(f"Z6 closed again {v}")
finally:
    c("VOLT 0"); time.sleep(.5); c("OUTP OFF")
    for x in ("vout 0","en cos 0","en lmr 0","k1 0"): con(x)
    W.sort(); print("WORST", f"{W[-1][0]:.1f} nA at {W[-1][1]}" if W else "-", "| fault", q("SYST:FAUL?"),flush=True)
