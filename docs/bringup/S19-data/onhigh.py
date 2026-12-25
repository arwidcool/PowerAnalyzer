# every read of HIGH's amplifier while LOW measures, from the raw stream: mean code by burst against OUT+; and HIGH's own codes at rest in forced HIGH
import numpy as np,sys
def rd(n):
    b=np.fromfile(f"D:/pio-build/raw/raw-{n}-1222.bin",np.uint8); k=len(b)//6232; b=b[:k*6232].reshape(k,6232)
    assert (b[:,:4]==b[0,:4]).all(); return b[:,88:4184].copy().view("<u2"),b[:,4184:]
for n in ("HO1","HO2"):
    c,f=rd(n); ch=f&7; ra=((ch==0)&((f>>4&3)==0)).sum(1); T=np.arange(len(c))*2.56e-3
    V=np.where(ch==3,c,0).sum(1)/np.maximum((ch==3).sum(1),1)*2.5/65536/.153976
    m=(ch==2)&(ra>500)[:,None]; N=m.sum(1); X=np.where(m,c,0).sum(1); i=np.flatnonzero(N>0); P=[]
    for g in np.split(i,np.flatnonzero(np.diff(i)>100)+1):
        if N[g].sum()>300:
            v=V[g]; q=X[g].sum()/N[g].sum(); P.append((T[g[0]],v.mean(),q,N[g].sum(),np.ptp(v)))
    print(n,"bursts",len(P)); [print("  t %5.1f  %5.2f V  code %.2f  = %6.0f uA from 1312.8  n %d  V span %.3f"%(p[0],p[1],p[2],(p[2]-1312.8)*38.147*2.5,p[3],p[4])) for p in P]
for n in ():
    c,f=rd(n); ch=f&7; m=(ch==2)&((f>>4&3)==0); N=m.sum(1); X=np.where(m,c,0).sum(1); V=np.where(ch==3,c,0).sum(1)/np.maximum((ch==3).sum(1),1)*2.5/65536/.153976
    d=abs(V-np.roll(V,40))+abs(V-np.roll(V,-40)); ok=(N>1000)&(d<.01); vr=np.round(V)
    print(n,"forced HIGH at rest:"," ".join("%d V %.2f (%.0f)"%(v,X[ok&(vr==v)].sum()/N[ok&(vr==v)].sum(),(ok&(vr==v)).sum()) for v in range(0,16) if (ok&(vr==v)).sum()>60))
