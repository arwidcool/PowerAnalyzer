import numpy as np
for n in ("HZ1","HZ2"):
    a=np.genfromtxt(f"D:/pio-build/tmp/ms-{n}.csv",delimiter=","); t,v,e,c,r=a[:,0],a[:,1],a[:,2]/1000,a[:,3],a[:,4]
    s=np.zeros(len(v)); s[1:-1]=(v[2:]-v[:-2])/2*1000; idx=np.flatnonzero(abs(s)>25); g=np.split(idx,np.flatnonzero(np.diff(idx)>200)+1)
    print(n,"range codes",np.unique(r,return_counts=True)); print("  t   from   to V  ms  mA mean | error beyond zero at rest, uA: whole move, by quarter of the move's voltage | valid")
    for q in g:
        b,d=q[0],q[-1]; A=(t>t[b]-1)&(t<t[b]-.02)&(r==2); B=(t>t[d]+.5)&(t<t[d]+1.8)&(r==2)
        if A.sum()<100 or B.sum()<100: continue
        va,vb,ea,eb=v[A].mean(),v[B].mean(),e[A].mean(),e[B].mean()
        if abs(vb-va)<1: continue
        k=np.arange(b,d+1); k=k[(r[k]==2)&(c[k]>200)]; x=e[k]-(ea+(eb-ea)*(v[k]-va)/(vb-va)); f=(v[k]-va)/(vb-va)
        print("%5.1f %5.2f %5.2f %4d %6.1f | %6.0f | %s | %.2f  rest %.0f %.0f"%(t[b],va,vb,len(k),46.1*(vb-va)/max(len(k),1),x.mean()," ".join("%6.0f"%x[(f>=h)&(f<h+.25)].mean() if ((f>=h)&(f<h+.25)).any() else "   .  " for h in (0,.25,.5,.75)),c[k].mean()/400,ea,eb))
