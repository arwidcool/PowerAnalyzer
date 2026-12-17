# zero with everything off: idlezero.py OUT.csv SECONDS    one line per 100 ms reading; console lines every 10 s
import socket,serial,sys,time
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb"); o=open(sys.argv[1],"w",buffering=1)
p=serial.Serial("COM17",921600,timeout=.05)
def con(c,w=.3): p.reset_input_buffer(); p.write((c+"\r").encode()); time.sleep(w); return p.read(4000).decode("utf-8","replace")
s.sendall(b"SENS:APER 0.1\n"); t0=time.time(); b=[]; last=0
while time.time()-t0<float(sys.argv[2]):
    s.sendall(b"MEAS?\n"); r=f.readline().decode().split(","); t=time.time()-t0; i=float(r[1])*1e6; o.write(f"{t:.2f},{i:.4f}\n"); b.append(i)
    if t-last>=10: last=t; print(f"{t:4.0f}s mean {sum(b)/len(b):+.4f} uA  low {min(b):+.4f} high {max(b):+.4f}",flush=True); b=[]
print(con("cal show")[-420:]); print("--- cal zero with the page open"); print(con("cal zero",3)); print(con("faults"))
