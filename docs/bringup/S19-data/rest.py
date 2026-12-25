import numpy as np
for f in("tx-new-RZ12","tx-new-RZ14","tx-new-MV8","tx-new-REP5","tx-0211-FS1","tx-0211-FS4","tx-0211-FS2","tx-0211-FS5","tx-0211-FS3"):
    a=np.genfromtxt(f"D:/pio-build/tmp/{f}.csv",delimiter=","); v=a[:,1]; mv=np.flatnonzero(abs(np.diff(v))>.004)+1; mv=mv[np.r_[True,np.diff(mv)>3]]; e=np.r_[mv,len(a)]; R,N=[],[]
    for p,q in zip(e[:-1],e[1:]):
        s=a[p+11:q-2]
        if len(s)>=6 and s[:,1].mean()>.3 and (s[:,4]==0).all(): R.append(s[:,2].mean()); N.append(s[:,2].std())
    R=np.abs(R); print("%-12s stops %2d offset nA median %5.1f worst %6.1f | noise nA median %5.1f worst %6.1f"%(f,len(R),np.median(R),R.max(),np.median(N),max(N)))
