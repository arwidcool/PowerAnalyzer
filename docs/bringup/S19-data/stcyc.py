# stcyc.py OUT N : self-test at switch-on, N cycles per case; console lines (SENSE+/OUT+ at a FAIL) and SCPI fault, live
import socket,serial,sys,time,re,threading
src=open(__file__.replace("stcyc","rawcap2"),encoding="utf-8").read()
ip=re.search(r"192\.168\.\d+\.\d+",src)[0]
o=open(sys.argv[1],"w",buffering=1); T=time.time()
def p(x): x="%8.3f  %s"%(time.time()-T,x); print(x,flush=True); o.write(x+"\n")
k=socket.create_connection((ip,5025),4); k.settimeout(4)
def w(c): k.sendall((c+"\n").encode())
def q(c):
    w(c); b=b""
    while not b.endswith(b"\n"): b+=k.recv(400)
    return b.decode().strip()
sp=serial.Serial("COM17",921600,timeout=.1); stop=False
def rd():
    b=b""
    while not stop:
        b+=sp.read(500)
        while b"\n" in b:
            l,b=b.split(b"\n",1); l=l.decode("utf-8","replace").strip()
            if l: p("con "+l)
threading.Thread(target=rd,daemon=True).start()
try:
    p("fault before: "+q("SYST:FAUL?"))
    sp.write(b"clear\r"); time.sleep(.5)
    f=q("SYST:FAUL?"); p("fault after clear: "+f)
    if not f.startswith("0"): raise SystemExit("fault stays")
    w("CURR 0.1")
    for v,gap in ((12,3.0),(12,1.7),(5,2.0)):
        for i in range(int(sys.argv[2])):
            w("VOLT %g"%v); w("OUTP ON"); time.sleep(3.0)
            f=q("SYST:FAUL?"); on=q("OUTP?"); p("case %g V gap %.1f run %d: outp %s fault %s"%(v,gap,i,on,f))
            if not f.startswith("0"):
                sp.write(b"ads\r"); time.sleep(.6); sp.write(b"clear\r"); time.sleep(.5)
            w("OUTP OFF"); time.sleep(gap)
finally:
    w("OUTP OFF"); time.sleep(.5); p("end: outp "+q("OUTP?")+" fault "+q("SYST:FAUL?")); stop=True
