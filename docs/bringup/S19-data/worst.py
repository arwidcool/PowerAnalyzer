import numpy as np,sys
for n in sys.argv[2:]:
    a=np.genfromtxt(f"D:/pio-build/tmp/{sys.argv[1]}-{n}.csv",delimiter=","); v=a[:,1]; mv=np.flatnonzero(abs(np.diff(v))>.05)+1; mv=mv[np.r_[True,np.diff(mv)>5]]; e=np.r_[mv,len(a)]
    for p,q in zip(e[:-1],e[1:]):
        if q-p>12 and p>3:
            d=v[p+8]-v[p-2]; x=np.nanmax(abs(a[p-1:p+2,2]))/1e3
            if (abs(d)<1.3 and x>8) or (d>1.3 and x>30): print(n,"t %.1f  %.2f -> %.2f V  %.1f uA, ranges %s, uA %s"%(a[p,0],v[p-2],v[p+8],x,a[p-2:p+4,4].astype(int),np.round(a[p-2:p+4,2]/1e3,1)))
