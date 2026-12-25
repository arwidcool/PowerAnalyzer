# jointstep.py V:SECS .. : drives the set voltage only, for the PC app's own raw record (HW-26 26.327). No stream, no console here.
import socket,sys,time
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
def q(x): s.sendall((x+"\n").encode()); return f.readline().decode().strip()
def c(x): s.sendall((x+"\n").encode()); time.sleep(.05)
z=q("SYST:FAUL?"); bad=""
if not z.startswith("0"): sys.exit("FAULT BEFORE TEST: "+z)
try:
    c("CURR 0.1"); on=False
    for a in sys.argv[1:]:
        v,t=a.split(":"); c("VOLT "+v)
        if not on: c("OUTP ON"); on=True
        print(time.strftime("%H:%M:%S"),v,"V",flush=True); e=time.time()+float(t)
        while time.time()<e:
            time.sleep(min(5,max(.01,e-time.time()))); z=q("SYST:FAUL?")
            if not z.startswith("0"): bad=z; break
        if bad: break
finally:
    c("OUTP OFF"); c("VOLT 0"); print("end",time.strftime("%H:%M:%S"),bad or "no fault","OUTP",q("OUTP?"),flush=True)
