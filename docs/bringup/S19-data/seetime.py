# offset of 0.1 s readings by time after the last step, resting stops only
import numpy as np
for f in("tx-new-REP5","tx-0220-FS3","tx-0220-FS6"):
    a=np.genfromtxt(f"D:/pio-build/tmp/{f}.csv",delimiter=","); v=a[:,1]; mv=np.flatnonzero(abs(np.diff(v))>.004)+1; mv=mv[np.r_[True,np.diff(mv)>3]]; e=np.r_[mv,len(a)]
    for lo,hi in((1,2),(2,5),(5,11),(11,20),(20,50)):
        x=[abs(a[p+lo+1:p+hi+1,2].mean()) for p,q in zip(e[:-1],e[1:]) if q-p>hi+2 and a[p+lo+1:p+hi+1,1].mean()>.3 and (a[p+lo+1:p+hi+1,4]==0).all()]
        if x: print("%-12s %.1f to %.1f s after a step: n %2d median %7.1f worst %8.1f nA"%(f,lo/10,hi/10,len(x),np.median(x),max(x)))
