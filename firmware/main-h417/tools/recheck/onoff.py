# output off and on in one raw record: longest stretch without a valid current reading, and what it held
from cclib import *
import threading
w("VOLT 5"); w("OUTP ON"); time.sleep(1.5); ev=[]
def mv():
    for i in range(5):
        time.sleep(1.2); w("OUTP OFF"); ev.append(("off",time.time())); time.sleep(1.8); w("OUTP ON"); ev.append(("on",time.time()))
t=threading.Thread(target=mv); t.start(); st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(3); st.connect((IP,5026)); t0=time.time(); B=[]
while time.time()-t0<16.5: B.append(st.recv(1<<16))
t.join(); st.close(); w("OUTP OFF"); F=6232; b=np.frombuffer(b"".join(B),np.uint8); m=len(b)//F; a=b[:m*F].reshape(m,F); b.tofile("D:/pio-build/raw/onoff-"+time.strftime("%m%d-%H%M%S")+".bin")
sq=a[:,12:16].copy().view("<u4").reshape(-1).astype(np.int64); c=a[:,88:4184].copy().view("<u2").reshape(-1); f=a[:,4184:].reshape(-1).astype(int); k=f&7; v=(f>>4)&3; T=np.arange(len(f))+np.cumsum(((f>>5)&6)|((f>>3)&1))
ok=(k<=2)&(v==0)&(c>0); g=np.diff(T[ok]); j=np.argsort(g)[::-1][:8]; to=T[ok]
print("frames",m,"missing",int((np.diff(sq)-1).sum()),"code 0 readings",int(((c==0)&(k<=2)).sum()),"valid %.3f %%"%(100*ok.sum()/((k<=2).sum())))
for x in sorted(j,key=lambda x:to[x]): print("  %.3f s: %.3f ms without a valid current reading"%(to[x]/1e6,g[x]/1e3))
print("commands at",[ "%s %.2f"%(e,x-t0) for e,x in ev],q("SYST:FAUL?"),q("SYST:STR?"))
