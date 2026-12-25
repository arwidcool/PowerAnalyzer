# time traces of single small falls, raw codes, 0.64 ms means: OUT+, capacitor current C dV/dt, read current, charge error
import numpy as np,sys
Q=512; dt=Q*1.25e-6; out=[]
for n in ("REP4","REP5","LV7","LV8"):
    b=np.fromfile(f"D:/pio-build/raw/raw-{n}-1222.bin",np.uint8); k=len(b)//6232; b=b[:k*6232].reshape(k,6232)
    f=b[:,4184:].reshape(-1,Q); c=b[:,88:4184].copy().view("<u2").reshape(-1,Q); ch=f&7; st=f>>4&3
    v3=(ch==3)&(st==0); V=np.where(v3,c,0).sum(1)/np.maximum(v3.sum(1),1)*2.5/65536/.153976
    N=[];X=[]
    for r in(0,1,2):
        m=(ch==r)&(st==0); N.append(m.sum(1)); X.append(np.where(m,c,0).sum(1)/np.maximum(m.sum(1),1))
    N=np.array(N); X=np.array(X); lowI=(X[0]*38.147-50080)*.25e-3; midI=(X[1]*38.147-50080)*.025*.992929
    # falls: voltage 60 points later lower by .3 to 1.3 V, flat before
    d=np.zeros(len(V)); d[:-8]=V[8:]-V[:-8]
    s=np.flatnonzero((d[1:]<-.02)&(d[:-1]>=-.02)); last=-999
    for p in s:
        if p-last<200 or p<60 or p+260>len(V): continue
        last=p; a=V[p-40:p-5].mean(); z=V[p+220:p+255].mean(); D=z-a
        if not(-1.35<D<-.3) or np.ptp(V[p-40:p-5])>.01: continue
        w=slice(p-20,p+250); dom=N[:,w].argmax(0); pure=N[:,w].max(0)>.95*N[:,w].sum(0)
        base=np.median(lowI[p-40:p-5]); mids=(dom==1)
        i=np.where(mids,midI[w],lowI[w]); out.append((n,a,D,V[w],i,mids,pure,base))
print(len(out),"falls")
C=lambda v:46.1+.018*(v-7)
import collections; T=collections.defaultdict(list)
for n,a,D,v,i,m,pu,ba in out:
    # MID zero: from late rest cannot be seen in LOW; use offset so that reading in MID joins LOW -> report raw
    dv=np.gradient(v)/dt; T[(int(a//4)*4,round(-D,1))].append((v-v[0],C(v)*dv,i,m))
for key in sorted(T):
    g=T[key]
    if len(g)<3: continue
    v=np.mean([x[0] for x in g],0); I=np.mean([x[1] for x in g],0); r=np.mean([x[2] for x in g],0); mm=np.mean([x[3] for x in g],0)
    print("from %d..%d V, down %.1f V, n %d"%(key[0],key[0]+4,key[1],len(g)))
    print("  t ms "," ".join("%6.1f"%((j-20)*dt*1e3) for j in range(16,150,6)))
    for nm,x in(("dV mV",v*1e3),("CdV/dt",I),("read uA",r),("diff",r-I),("in MID%",mm*100)): print("  %-7s"%nm," ".join("%6.0f"%np.mean(x[j-1:j+2]) for j in range(16,150,6)))
np.save("D:/pio-build/tmp/falls.npy",np.array(out,dtype=object),allow_pickle=True)
