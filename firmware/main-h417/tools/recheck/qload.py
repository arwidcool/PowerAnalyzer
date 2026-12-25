# page-like load without a page: stream reader, 8 questions 10 times a second, a voltage step every 5 s. Prints each long loop pass.
from cclib import *
import threading
S=float(sys.argv[1]); stop=[0]; lost=[0]
def rd():
    st=socket.socket(); st.settimeout(5); st.connect((IP,5026)); b=bytearray(); last=None
    import struct
    while not stop[0]:
        b+=st.recv(1<<16)
        while len(b)>=6232:
            x=struct.unpack_from("<I",b,12)[0]; lost[0]+=0 if last is None else x-last-1; last=x; del b[:6232]
def ask():
    s=socket.create_connection((IP,5025),4); s.settimeout(3)
    while not stop[0]:
        for c in ("DIG:ENAB?;DIG:LEV?;DIG:DIR?;DIG:OUTP?;DIG:LIST?","SYST:ERR?","MEAS?","SYST:ERR?","SYST:ERR?","VOLT?","CURR?","OUTP?","SENS:CURR:RANG?","STAT:OPER:COND?","STAT:QUES:COND?"): s.sendall((c+"\n").encode()); s.recv(300)
        time.sleep(.06)
T=[threading.Thread(target=f) for f in (rd,ask)]; [t.start() for t in T]
w("CURR 0.5"); w("VOLT 5"); w("OUTP ON"); con("loop"); t0=time.time(); V=(5,3.3,9,12,1.8,5,14.5,7,2.5,5,10,6); i=0; nx=0; n=0; ws=0
try:
    while time.time()-t0<S:
        if time.time()>nx: w("VOLT %g"%V[i%12]); i+=1; nx=time.time()+5; tv=time.time()
        r=con("loop",.12); m=re.search(r"longest pass (\d+) us, longest task (\S+)",r); time.sleep(.05)
        if m:
            n+=1; p=int(m[1]); ws=max(ws,p)
            if p>6000: print("%.1f s, %.0f ms after a step to %g: pass %d %s | %s | %s"%(time.time()-t0,(time.time()-tv)*1e3,V[(i-1)%12],p,m[2],(re.search(r"longest command (.*)",r) or ["",""])[1].strip(),(re.search(r"interrupts: (.*)",r) or ["",""])[1].strip()),flush=True)
finally: stop[0]=1; w("OUTP OFF"); w("VOLT 5"); w("CURR 0.1")
print(n,"windows, worst",ws,"frames missing",lost[0],q("SYST:FAUL?"),q("SYST:STR?"))
