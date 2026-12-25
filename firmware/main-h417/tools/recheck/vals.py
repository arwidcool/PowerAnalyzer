# Is every sample right while the DAC is written? Output off, each channel sits still. About 47,000 writes. python -u vals.py
from cclib import *
import threading
F=6232
def rec(sec,go):
    st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(3); st.connect((IP,5026)); t=threading.Thread(target=go); t.start(); t0=time.time(); B=[]
    while time.time()-t0<sec: B.append(st.recv(1<<16))
    st.close(); t.join(); b=np.frombuffer(b"".join(B),np.uint8); m=len(b)//F; a=b[:m*F].reshape(m,F); f=a[:,4184:].reshape(-1).astype(int)
    return a[:,88:4184].copy().view("<u2").reshape(-1).astype(int),f&7,(f>>4)&3,((f>>5)&6)|((f>>3)&1)
w("OUTP OFF"); t0=time.time()
while "zero sweep idle" not in con("cal show zl",1.8) and time.time()-t0<130: time.sleep(3)   # the zero sweep moves the voltage by itself. Never "zsweep" to ask: it starts one
time.sleep(1.5); con("vset raw 3000",.3); time.sleep(.5)
def go(): time.sleep(.15); [con("vset raw %d"%(30000 if i%2==0 else 3000),.24) for i in range(22)]
try: c,k,v,L=rec(6,go)
finally: w("VOLT 5"); con("vset raw 3000",.2)
bad=0
for ch,lim in ((0,400),(3,100)):
    x=c[(k==ch)&(v==0)]; bad+=int((np.abs(x-np.median(x))>lim).sum())
print("samples %d, wrong %d, not measured %d"%(len(c),bad,L.sum())); print(" ".join(l.strip() for l in con("acq",.3).splitlines() if "slot" in l)); print(q("SYST:FAUL?"),q("OUTP?"))
