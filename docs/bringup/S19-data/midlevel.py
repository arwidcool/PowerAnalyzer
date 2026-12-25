# MID amplifier: measured code against the code the known capacitor current should give, by output level. Raw codes, 0.64 ms means.
import numpy as np
Q=512; A=[]
for n in ("REP4","REP5","REP6","LV7","LV8","MV6","MV7","MV8","MV9","RS1"):
    b=np.fromfile(f"D:/pio-build/raw/raw-{n}-1222.bin",np.uint8); k=len(b)//6232; b=b[:k*6232].reshape(k,6232)
    f=b[:,4184:].reshape(-1,Q); c=b[:,88:4184].copy().view("<u2").reshape(-1,Q); ch=f&7; st=f>>4&3
    v3=(ch==3)&(st==0); V=np.where(v3,c,0).sum(1)/np.maximum(v3.sum(1),1)*2.5/65536/.153976
    m=(ch==1)&(st==0); N=m.sum(1); X=np.where(m,c,0).sum(1)/np.maximum(N,1); s=np.zeros(len(V)); s[3:-3]=(V[6:]-V[:-6])/6/(Q*1.25e-6); s2=np.zeros(len(V)); s2[1:-1]=(V[2:]-V[:-2])/2/(Q*1.25e-6)
    acc=np.zeros(len(V)); acc[3:-3]=abs(s2[5:-1]-s2[1:-5])
    good=(N>240)&(np.roll(N,1)>240)&(np.roll(N,-1)>240)&(V>.4)&(acc<12)&(np.roll(N,3)>240)
    A.append(np.c_[V,46.1*s*(1+.018/46.1*(V-7)),X,np.full(len(V),len(A))][good])
A=np.concatenate(A); np.save("D:/pio-build/tmp/level.npy",A); V,I,X=A[:,0],A[:,1],A[:,2]; print("points",len(A),"I range %.0f..%.0f uA"%(I.min(),I.max()))
K=40e-6*1e6/38.147   # codes per uA: 40 mV/mA
print("gain expected %.4f codes/uA"%K)
for v0 in range(0,15,2):
    g=(V>=v0)&(V<v0+2); hi=g&(I>1500)&(I<12000); 
    if hi.sum()<30: print(v0,"too few rises",hi.sum()); continue
    p=np.polyfit(I[hi],X[hi],1); r=X-np.polyval(p,I); o=[]
    for lo in (-1100,-1000,-900,-750,-600,-450,-300,-150,-50): 
        q=g&(I>=lo-60)&(I<lo+60); o.append("%d:%s"%(lo,"%.0f@%.0f"%(np.median(r[q])/p[0],np.median(X[q])) if q.sum()>4 else "-"))
    print("%2d-%2d V rises n %5d gain %.4f code at 0 mA %.0f | fall error uA @ code:"%(v0,v0+2,hi.sum(),p[0],p[1])," ".join(o),flush=True)
