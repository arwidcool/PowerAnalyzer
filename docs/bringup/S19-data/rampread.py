# readings through a ramp at the fastest rate: rampread.py V ...   prints every reading over 6 uA off
import socket,serial,sys,time
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); s.setsockopt(6,1,1); f=s.makefile("rb")
def c(x): s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
c("SENS:APER 0.002"); c("VOLT 0"); c("OUTP ON"); time.sleep(1.5); pv="0"
for v in sys.argv[1:]:
    c("VOLT "+v); t0=time.time(); b=[]
    while time.time()-t0<1.5:
        r=q("MEAS?").split(","); b.append((time.time()-t0,float(r[0]),float(r[1])*1e6))
    print(f"--- {pv} to {v} V, {len(b)} readings"); n=0
    for t,u,i in b:
        if abs(i-b[-1][2])>6 and n<14: n+=1; print(f"   {t*1e3:6.1f} ms {u:8.4f} V {i:+9.2f} uA")
    pv=v
c("OUTP OFF"); c("VOLT 0"); c("SENS:APER 0.1"); print(q("SYST:FAUL?"),q("OUTP?"))
