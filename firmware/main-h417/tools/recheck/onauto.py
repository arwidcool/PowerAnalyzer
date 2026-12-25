from cclib import *
import threading
def one(rng):
    con("range "+rng); w("VOLT 5"); w("CURR 0.1"); time.sleep(.5); st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(3); st.connect((IP,5026)); t0=time.time(); B=[]; on=False
    while time.time()-t0<1.6:
        B.append(st.recv(1<<16))
        if not on and time.time()-t0>.5: w("OUTP ON"); on=True
    st.close(); a1=q("OUTP?"); f1=q("SYST:FAUL?"); m=q("MEAS?"); w("OUTP OFF"); time.sleep(1.2); con("range auto")
    F=6232; b=np.frombuffer(b"".join(B),np.uint8); m_=len(b)//F; a=b[:m_*F].reshape(m_,F); c=a[:,88:4184].copy().view("<u2").reshape(-1).astype(float); f=a[:,4184:].reshape(-1).astype(int); k=f&7; v=(f>>4)&3; T=np.arange(len(f))+np.cumsum(((f>>5)&6)|((f>>3)&1)); ok=(k<=2)&(v==0)&(c>0); to=T[ok]; g=np.diff(to); vv=c[k==3]*2.5/65536/.153976; tv=T[k==3]; up=tv[np.argmax(vv>2.5)]/1e3 if (vv>2.5).any() else -1
    r=np.array([200.,2.,.02,1,1,1,1,1])[k]; i=((c*2.5/65536-.05008)/20/r*1e3)
    print("%-5s out %s %s | longest without a reading %.2f ms at %.0f ms, code 0: %d, 2.5 V at %.0f ms, V max %.3f | lowest current %.3f mA | %s"%(rng,a1,f1,g.max()/1e3,to[g.argmax()]/1e3,int(((c==0)&(k<=2)).sum()),up,vv.max(),i[ok].min(),m),flush=True)
for r in ("auto",)*6: one(r)
w("OUTP OFF"); print(q("SYST:FAUL?"))
