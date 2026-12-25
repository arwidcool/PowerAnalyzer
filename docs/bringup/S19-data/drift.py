# does the resting offset move within a run? stops at rest (from 1 s after a step), grouped by time; parts-NAME.npy from parts.py
import numpy as np
E=[0,33,70,110,150,190,230,275]
print("mean reading at rest, nA, by time in the run (stops); s:",E)
for n in("REP4-1222","REP5-1222","REP6-1222","FS3","FS6","FS7","FS8"):
    a=np.load(f"D:/pio-build/tmp/parts-{n}.npy"); t=a[:,0]-a[0,0]; g=(a[:,4]>.9)&(a[:,3]>-2e9); a=a[g]; t=t[g]; k=(t*10).astype(int); m=np.bincount(k); v,r,c=[np.where(m>20,np.bincount(k,a[:,j])/np.maximum(m,1),np.nan) for j in(1,2,3)]
    ok=np.zeros(len(v),bool)
    for i in range(10,len(v)):
        w=v[i-10:i+1]; ok[i]=not np.isnan(w).any() and abs(w-v[i]).max()<.02 and v[i]>.3
    i=np.flatnonzero(ok); S=[(q[0]/10,v[q].mean(),(r+c)[q].mean()) for q in np.split(i,np.flatnonzero((np.diff(i)>3)|(abs(np.diff(v[i]))>.05))+1) if len(q)>=8]; S=np.array(S)
    print("%-10s"%n," ".join("%7.1f(%d)"%(np.median(S[(S[:,0]>=p)&(S[:,0]<q),2]),((S[:,0]>=p)&(S[:,0]<q)).sum()) if ((S[:,0]>=p)&(S[:,0]<q)).any() else "      -   " for p,q in zip(E[:-1],E[1:])),flush=True)
