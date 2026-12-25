# readings at rest (from 1 s after a step, relay closed) of each run: best line over OUT+, and what stays around it
import numpy as np,os,re
for n in("REP4-1222","REP5-1222","REP6-1222","FS3","FS6","FS7","FS8"):
    p=f"D:/pio-build/tmp/parts-{n}.npy"
    if not os.path.exists(p): continue
    a=np.load(p); a[:,0]-=a[0,0]; a=a[(a[:,4]>.9)&(a[:,3]>-2e9)]; k=(a[:,0]*10).astype(int); m=np.bincount(k); v,r,c=[np.where(m>20,np.bincount(k,a[:,j])/np.maximum(m,1),np.nan) for j in(1,2,3)]
    ok=np.zeros(len(v),bool)
    for i in range(10,len(v)): ok[i]=np.nanmax(abs(v[i-10:i+1]-v[i]))<.02 and not np.isnan(v[i-10:i+1]).any() and v[i]>.3
    e=r+c; S=[]
    i=np.flatnonzero(ok); g=np.split(i,np.flatnonzero((np.diff(i)>3)|(abs(np.diff(v[i]))>.05))+1)
    for q in g:
        if len(q)>=8: S.append((q[0]/10,v[q].mean(),e[q].mean(),r[q].mean(),len(q)))
    S=np.array(S); t=S[S[:,0]>34]; s=S[S[:,0]<=33]
    def fit(x):
        w=np.ones(len(x)); A=np.c_[np.ones(len(x)),x[:,1]-7]
        for _ in range(20): z=np.linalg.lstsq(A*w[:,None],x[:,2]*w,rcond=None)[0]; w=np.sqrt(np.minimum(1,20/np.maximum(abs(x[:,2]-A@z),1e-6)))
        return z,x[:,2]-A@z
    z,d=fit(t); print("%-10s later stops %2d: line %6.1f nA at 7 V, %5.2f nA/V; |reading| median %.1f; around the line median %.1f 90%% %.1f worst %.1f"%(n,len(t),z[0],z[1],np.median(abs(t[:,2])),np.median(abs(d)),np.quantile(abs(d),.9),abs(d).max()),end="")
    if len(s)>4: z,d=fit(s); print(" | sweep stops %d: %.1f, %.2f"%(len(s),*z),end="")
    print(flush=True)
