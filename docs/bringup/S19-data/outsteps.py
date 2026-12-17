# the owner's way: output on, steps, output off, all by SCPI: outsteps.py OUT.csv V ...   5 s a step, 12 s after off
import socket,serial,sys,time
p=serial.Serial("COM17",921600,timeout=.05)
p.write(b"cal zero\r"); t=time.time(); r=b""
while time.time()-t<15 and b"zero" not in r[12:]: r+=p.read(500)
print(f"cal zero: {time.time()-t:.1f} s",r.decode("utf-8","replace").strip())
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb"); o=open(sys.argv[1],"w",buffering=1)
def c(x): s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
c("SENS:APER 0.05"); c("CURR 0.1"); c("VOLT 0"); t0=time.time()
def run(name,d):
    e=time.time(); b=[]
    while time.time()-e<d:
        r=q("MEAS?").split(","); t=time.time(); i=float(r[1])*1e6; o.write(f"{t-t0:.3f},{name},{float(r[0]):.5f},{i:.3f}\n"); b.append((t-e,i,float(r[0])))
    n=lambda a,z:[i for t,i,_ in b if a<=t<z]; m=lambda l:sum(l)/len(l) if l else float("nan"); rest=m(n(d-1.5,d))
    w=max(b,key=lambda x:abs(x[1]-rest)); print(f"{name:>8} {b[-1][2]:8.4f} V rest {rest:+.2f} uA | worst {w[1]-rest:+.2f} at {w[0]:.2f} s | 0.3-0.6 s {m(n(.3,.6))-rest:+.2f}  1-2 s {m(n(1,2))-rest:+.2f}",flush=True)
open("D:/pio-build/tmp/now.txt","w").write("Output steps"); run("off",2); c("OUTP ON"); run("on 0",5)
for v in sys.argv[2:]: c("VOLT "+v); run(v+" V",5)
c("OUTP OFF"); run("off",12); c("VOLT 0"); print(q("SYST:FAUL?"),q("OUTP?")); open("D:/pio-build/tmp/now.txt","w").write("Done, output off")
