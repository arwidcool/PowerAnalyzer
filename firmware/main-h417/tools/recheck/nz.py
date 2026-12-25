# noise at rest in the range in force, and the current around voltage steps, raw samples, nothing taken off. Load connected, off.
from cclib import *
import threading
F=6232
def rec(sec):
    st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(3); st.connect((IP,5026)); t=time.time(); B=[]
    while time.time()-t<sec: B.append(st.recv(1<<16))
    st.close(); b=np.frombuffer(b"".join(B),np.uint8); m=len(b)//F; a=b[:m*F].reshape(m,F); c=a[:,88:4184].copy().view("<u2").reshape(-1).astype(float); f=a[:,4184:].reshape(-1).astype(int); L=((f>>5)&6)|((f>>3)&1); return c,f&7,(f>>4)&3,np.arange(len(f))+np.cumsum(L)
R=np.array([200.,2.,.02,1,1,1,1,1])
def cur(c,k,v): z=(k<=2)&(v==0)&(c>0); return z,(c[z]*2.5/65536-.05008)/20/R[k[z]]*1e6
def slow(x,h=40000):
    c=np.concatenate(([0.],np.cumsum(x))); n=np.arange(len(x)); lo=np.maximum(0,n-h); hi=np.minimum(len(x),n+h+1); return (c[hi]-c[lo])/(hi-lo)
def mean(x,n): return x[:len(x)//n*n].reshape(-1,n).mean(1)
w("CURR 1"); w("OUTP OFF"); time.sleep(3)
try:
    for V in (0,1,3,5,9,12,14.5):
        if V: w("VOLT %g"%V); w("OUTP ON"); time.sleep(4)
        c,k,v,T=rec(2.2); z,i=cur(c,k,v); kk=k[z]; d=i-slow(i); d=d[50000:-50000]; r=np.bincount(kk,minlength=3)[:3]; u=c[(k==3)&(v==0)]*2.5/65536/.153976*1e3
        a=[mean(d,n).std()*1e3 for n in (1,2,80,800,8000)]
        print("%s range %s | current noise nA rms: raw %.0f, 400 kSPS %.0f, 0.1 ms %.1f, 1 ms %.1f, 10 ms %.1f | peak to peak raw %.2f uA, 400 kSPS %.2f uA | voltage raw %.2f mV rms, 1 ms %.3f"%("off   " if not V else "%4g V"%V,"LMH"[r.argmax()],*a,np.ptp(d),np.ptp(mean(d,2)),u.std(),mean(u,200).std()),flush=True)
    for a,b in ((5,5.05),(5,5.2),(5,6),(5,9),(9,5),(1,12),(12,1)):
        w("VOLT %g"%a); time.sleep(1.2); t=threading.Timer(.1,lambda:w("VOLT %g"%b)); t.start(); c,k,v,T=rec(.9); t.join(); z,i=cur(c,k,v); tt=T[z]; m0=np.median(i[tt<80000]); d=(i-m0)/1e3; on=tt[np.argmax(abs(mean(d,1))>.02)] if (abs(d)>.02).any() else 0
        g=mean(d,80); print("%g to %g V: raw peak %+.2f / %+.2f mA, 0.1 ms means %+.2f / %+.2f mA, back within 0.02 mA after %.0f ms"%(a,b,d.max(),d.min(),g.max(),g.min(),(tt[len(d)-1-np.argmax(abs(d[::-1])>.02)]-on)/1e3),flush=True)
finally: w("OUTP OFF"); w("VOLT 5"); w("CURR 0.1"); print(q("SYST:FAUL?"))
