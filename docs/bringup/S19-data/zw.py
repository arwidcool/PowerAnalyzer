import numpy as np,sys
# sweeps back to back, then K1 closed: every stop, with the line in use at the time; then each sweep's own line
a=np.genfromtxt(f"D:/pio-build/tmp/tx-0220-{sys.argv[1]}.csv",delimiter=","); v=a[:,1]
ch=np.flatnonzero(abs(np.diff(v))>.02)+1; ch=ch[np.r_[True,np.diff(ch)>3]]; e=np.r_[ch,len(a)]
for p,q in zip(e[:-1],e[1:]):
    s=a[p+11:q-1]; s=s[(s[:,4]==0)]
    if len(s)<12 or s[:,1].mean()<.3: continue
    y=s[:,2]; k=len(y)//2; print("%6.1f s %6.2f V %6.1f nA +-%4.1f  second half %6.1f"%(a[p,0],s[:,1].mean(),y.mean(),2*y.std()/len(y)**.5,y[k:].mean()))
