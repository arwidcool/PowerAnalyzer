# staircase for the soak + table fit: t, setpoint, OUT+, shown current; one line per 0.1 s window. stair.py out.txt
import socket,time,serial,sys
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
c=lambda x:s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.2)
def con(x,w=.6): sp.reset_input_buffer(); sp.write((x+"\r").encode()); time.sleep(w)
P=[(1,20),(5,20),(15,25),(5,25),(10,15),(3,20),(15,20),(1,25),(8,15),(12,15),(2,25),(0.5,20)]
o=open(sys.argv[1],"w")
try:
    c("CURR 0.1"); c("VOLT 0"); c("SENS:APER 0.1"); c("OUTP ON"); time.sleep(1.5); c("OUTP OFF"); time.sleep(1)
    for x,w in (("k1 0",.3),("en lmr 1",.8),("en cos 1",1.5)): con(x,w)
    t0=time.time()
    for v,h in P:
        sp.write(f"vout {v}\r".encode()); te=time.time()+h
        while time.time()<te:
            r=q("MEAS?").split(","); line=f"{time.time()-t0:8.3f} {v:6.2f} {float(r[0]):9.5f} {float(r[1])*1e9:+10.1f}"
            o.write(line+"\n"); o.flush()
        print(f"{v:5.2f} V done, t {time.time()-t0:.0f} s, last {line}",flush=True)
finally:
    for x in ("vout 0","en cos 0","en lmr 0","k1 0"): con(x,.4)
    print("fault",q("SYST:FAUL?"),flush=True)
