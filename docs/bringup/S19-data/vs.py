# same step list before (old firmware, old app) and after (new firmware, new app)
import numpy as np
def ev(f):
    a=np.genfromtxt(f"D:/pio-build/tmp/{f}.csv",delimiter=","); v=a[:,1]; mv=np.flatnonzero(abs(np.diff(v))>.05)+1; mv=mv[np.r_[True,np.diff(mv)>12]]; e=np.r_[mv,len(a)]; U,D,R,N,E=[],[],[],[],[]
    for p,q in zip(e[:-1],e[1:]):
        if q-p<14 or p<4: continue
        d=v[q-2]-v[p-2]; x=np.nanmax(abs(a[p-1:p+10,2]))/1e3; (U if d>0 else D).append(x); s=a[p+20:q-2,2]
        if len(s)>9 and v[q-2]>.3: R.append(np.mean(s)); N.append(np.std(s))
    return U,D,R,N
for o,n in(("tx-new-MV8","tx-0211-FS2"),("tx-new-RZ12","tx-0211-FS1"),("tx-new-REP5","tx-0211-FS3")):
    for f in(o,n):
        U,D,R,N=ev(f); m=lambda x,k:"n %2d med %5.1f 90%% %5.1f worst %5.1f"%(len(x),np.median(np.abs(x)),np.percentile(np.abs(x),90),np.max(np.abs(x))) if len(x) else "-"
        print("%-12s rises uA %s | falls uA %s | rest nA %s | noise nA %s"%(f,m(U,0),m(D,0),m(R,0),m(N,0)))
