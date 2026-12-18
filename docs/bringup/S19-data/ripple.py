# raw sample spread of OUT+ and LOW at a steady voltage, relay open: is there ripple the means hide?
import socket,time,sys
cs=socket.create_connection(("192.168.0.104",5024),3); cs.settimeout(.05)
def con(x,w=.4):
    cs.sendall((x+"\r").encode()); b=b""; t=time.time()
    while time.time()-t<w:
        try: b+=cs.recv(8192)
        except socket.timeout: pass
    return b.decode("ascii","replace")
def P(s): print(s,flush=True)
f=con("faults",.5); P(" ".join(f.split())[:120])
try:
    con("cal learn 0")
    sc=socket.create_connection(("192.168.0.104",5025),3)
    for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
    time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.close()
    con("cal dead 1"); con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6)
    for V in sys.argv[1:]:
        con(f"vout {V}"); time.sleep(6); con("acq stats",.8); time.sleep(3)
        s=con("acq stats",1.0); P(f"--- {V} V"); 
        for l in s.splitlines():
            if any(k in l for k in ("window","IN0","I mean","IN3","OUT+")): P(l.rstrip()[:170])
        P(" ".join(con("cmp",.6).split())[:150]); P(" ".join(con("hold",.5).split())[:200]); P(" ".join(con("pump",.5).split())[:160])
finally:
    for x in ["vout 0","en cos 0","en lmr 0","k1 0","cal dead 0","cal learn 1"]: con(x)
    P(" ".join(con("faults",.5).split())[:120])
