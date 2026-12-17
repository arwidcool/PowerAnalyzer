# The 47 uF on OUT+ alone: LDO on, relay open, voltage steps, current and voltage against time.
#   capsoak.py OUT.csv  V:SECONDS ...        one line per reading: t, set V, V, uA
import serial,socket,sys,time
out=open(sys.argv[1],"w",buffering=1); steps=[(float(a.split(":")[0]),float(a.split(":")[1])) for a in sys.argv[2:]]
p=serial.Serial("COM17",921600,timeout=.05)
def con(x,w=.3): p.reset_input_buffer(); p.write((x+"\r").encode()); time.sleep(w); r=p.read(3000).decode("utf-8","replace"); return " ".join(r.split())
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); s.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1); f=s.makefile("rb")
def q(c): s.sendall((c+"\n").encode()); return f.readline().decode().strip()
def note(t): open("D:/pio-build/tmp/now.txt","w").write(t)
try:
    s.sendall(b"SENS:APER 0.01\n")
    for c in ("clear","vout 0","k1 0","range auto","iset ma 100"): con(c)
    print(con("en lmr 1",.7)[-60:]); print(con("en cos 1",1.2)[-90:],flush=True); t0=time.time(); last=0
    def rec(v,until):
        global last
        while time.time()-t0<until:
            t=time.time(); r=q("MEAS?").split(","); out.write(f"{t-t0:.4f},{v},{float(r[0]):.5f},{float(r[1])*1e6:.3f}\n")
            if t-t0-last>10: last=t-t0; print(f"{last:5.0f}s  set {v:5.2f}  {float(r[0]):8.4f} V  {float(r[1])*1e6:+8.2f} uA",flush=True)
    end=4; rec(0,end)
    for v,d in steps:
        note(f"Capacitor only, relay open, {v:g} V"); p.reset_input_buffer(); p.write(f"vout {v}\r".encode()); out.write(f"# {time.time()-t0:.4f} {v}\n"); end+=d; rec(v,end)
    print(q("SYST:FAUL?"),q("SYST:HARD?"))
finally:
    for c in ("vout 0","en cos 0","en lmr 0"): con(c)
    print("OUTP",q("OUTP?"),"EN",q("SYST:HARD?")); note("Done, output off")
