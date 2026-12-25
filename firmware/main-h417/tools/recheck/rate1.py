# rate1.py TAG: the sample order on the unit, by range and voltage. One line per reading, streamed. Output off at the end.
import sys,time,socket,struct,os
sys.path.insert(0,"D:/pio-build/tmp")
import numpy as np
from cclib import q,w,con,IP
tag=sys.argv[1]; F=6232; R=[200.,2.,.02]
def grab(sec,name):
    st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(3); st.connect((IP,5026)); t=time.time(); B=[]
    while time.time()-t<sec: B.append(st.recv(1<<16))
    st.close(); d=b"".join(B); assert not os.path.exists(name); open(name,"wb").write(d)
    m=len(d)//F; a=np.frombuffer(d,np.uint8)[:m*F].reshape(m,F)
    seq=a[:,12:16].copy().view("<u4").reshape(-1).astype(np.int64); sps=int(a[0,40:44].copy().view("<u4")[0])
    return seq,sps,a[:,88:4184].copy().view("<u2").reshape(-1).astype(float),a[:,4184:].reshape(-1)
def show(what,sec=2.0):
    n=time.strftime("D:/pio-build/raw/raw-RATE-"+tag+"-%m%d-%H%M%S.bin"); seq,sps,c,f=grab(sec,n)
    k=f&7; v=(f>>4)&3; N=len(c); ok=v==0; lost=int((np.diff(seq)-1).sum())
    s=f"{what:26s} sps {sps} I {((k<=2)&ok).sum()/N*sps:8.0f}/s V {((k==3)&ok).sum()/N*sps:8.0f}/s bad {100*(~ok).mean():.3f}% lost {lost}"
    u=c[(k==3)&ok]*2500/65536/.153976; s+=f" | V {u.mean():10.3f} mV rms {u.std():.3f} min {u.min():.1f} max {u.max():.1f}"
    p=np.arange(N)&1
    for r in range(3):
        z=(k==r)&ok
        if z.sum()>500:
            i=(c*2.5/65536-.05008)/20/R[r]*1e6; x=i[z]; e=i[z&(p==0)]; o=i[z&(p==1)]
            s+=f" | {'LOW MID HIGH'.split()[r]} {x.mean():.4f} uA rms {x.std():.4f} odd-even {(o.mean()-e.mean()) if len(o) else float('nan'):.4f}"
            L=len(x)//400*400; s+=f" 1ms rms {x[:L].reshape(-1,400).mean(1).std():.4f}"
    print(s,flush=True)
assert q("SYST:FAUL?").startswith("0"),q("SYST:FAUL?")

show("output off")
w("CURR 0.1"); 
for V in (1,5,12):
    w(f"VOLT {V}"); w("OUTP ON"); time.sleep(4); show(f"{V} V auto"); print("   meas",q("MEAS:VOLT?"),q("MEAS:CURR?"),flush=True)
    if V==5:
        for g in ("mid",): con("range "+g); time.sleep(1.5); show(f"{V} V {g}")
        con("range auto"); time.sleep(1)
w("OUTP OFF"); w("VOLT 5"); print("fault",q("SYST:FAUL?"),"str",q("SYST:STR?"),flush=True)
