# one ramp step (80 slots = 100 us) folded on the DAC write: current and OUT+ in steady rises and falls
import numpy as np
acc={}
for n in ("RZ14-1223","MV8-1222"):
    b=np.fromfile(f"D:/pio-build/raw/raw-{n}.bin",np.uint8); k=len(b)//6232; b=b[:k*6232].reshape(k,6232); F=b[:,4184:].reshape(-1); c=b[:,88:4184].copy().view("<u2").reshape(-1).astype(np.float32); ch=F&7; st=F>>4&3
    d=np.flatnonzero(st==1); s=d[np.r_[True,np.diff(d)>1]]; g=np.diff(s)
    for i in range(6,len(s)-6):
        if not (abs(g[i-6:i+6]-76)<=2).all(): continue
        a=s[i]; w=np.arange(a-10,a+76); C=c[w]; H=ch[w]; ok=st[w]==0; cur=ok&(H<3); vo=ok&(H==3)
        if len(np.unique(H[cur]))!=1: continue
        r=int(H[cur][0]); slope=c[a+300:a+380][ch[a+300:a+380]==3].mean()-c[a-380:a-300][ch[a-380:a-300]==3].mean(); key=("LOW","MID","HIGH")[r]+(" rise" if slope>0 else " fall")
        acc.setdefault(key,[]).append(np.r_[np.where(cur,C,np.nan),np.where(vo,C,np.nan)-c[a-20:a-4][ch[a-20:a-4]==3].mean(),slope])
for k,x in acc.items():
    x=np.array(x); i=np.nanmean(x[:,:86],0); v=np.nanmean(x[:,86:172],0); u=dict(MID=.947,HIGH=94.7).get(k.split()[0],.0095)
    print(k,"n",len(x),"mean current %.0f uA"%((np.nanmean(i)-1300)*u)); s=lambda y,q:" ".join("%6.0f"%np.nanmean(y[j:j+4]*q) for j in range(0,84,4))
    print("  slot  "," ".join("%6d"%(j-10) for j in range(0,84,4))); print("  uA    ",s(i-1300,u)); print("  dV uV ",s(v,247.7))
