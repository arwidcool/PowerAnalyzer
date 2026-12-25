# pauses from the raw stream while the voltage moves; frame gaps; counter before and after closing
from cclib import *
import threading
print("str",q("SYST:STR?"))
w("VOLT 1"); w("CURR 1"); w("OUTP ON"); time.sleep(2)
def mv():
    for v in (5,9,12,3.3,14.5,2.5,5,1,12,5): w("VOLT %s"%v); time.sleep(1)
t=threading.Thread(target=mv); t.start(); st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(3); st.connect((IP,5026)); B=[]; e=time.time()+11
while time.time()<e: B.append(st.recv(1<<16))
t.join(); print("str open",q("SYST:STR?")); st.close(); time.sleep(1.5); print("str closed",q("SYST:STR?")); w("OUTP OFF"); w("VOLT 5"); w("CURR 0.1")
F=6232; b=np.frombuffer(b"".join(B),np.uint8); m=len(b)//F; a=b[:m*F].reshape(m,F); sq=a[:,12:16].copy().view("<u4").reshape(-1); print("frames",m,"missing",int((np.diff(sq.astype(np.int64))-1).sum()))
f=a[:,4184:].reshape(-1).astype(int); L=((f>>5)&6)|((f>>3)&1); P=[]; i=np.flatnonzero(L); p=-9
for x in i:
    if x==p+1 and L[p]==7: P[-1]+=L[x]
    else: P.append(int(L[x]))
    p=x
P=np.array(P if len(P) else [0]); print("pauses",len(P),"mean %.2f"%P.mean(),"max",P.max(),"7 or more %.1f %%"%(100*(P>=7).mean()),np.bincount(P).tolist()); print(q("SYST:FAUL?"))
