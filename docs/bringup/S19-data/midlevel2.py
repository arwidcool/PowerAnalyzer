import numpy as np
A=np.load("D:/pio-build/tmp/level.npy"); V,I,X=A[:,0],A[:,1],A[:,2]; K=1/(25*38.147*.992929e-3)
print("K %.4f codes/uA; columns: current uA, value: error uA @ mean code (points)"%K); T=[]
L=(-1000,-900,-800,-650,-500,-350,-200,-100)
for v0 in range(0,15,1):
    g=(V>=v0)&(V<v0+1); z=g&(abs(I)<40)
    if z.sum()<8: continue
    x0=np.median(X[z]); o=[]
    for l in L:
        q=g&(abs(I-l)<50)
        if q.sum()>7:
            e=np.median(X[q]-K*I[q]-x0)/K; T.append((v0+.5,l,e,np.median(X[q]))); o.append("%4.0f@%-4.0f(%d)"%(e,np.median(X[q]),q.sum()))
        else: o.append("   -        ")
    r=g&(I>2000)&(I<9000); print("%2d V rest %.0f |"%(v0,x0)," ".join(o),"| rises 2-9 mA: %s"%("%.0f uA/mA (%d)"%(np.median((X[r]-K*I[r]-x0)/K/I[r]*1000),r.sum()) if r.sum()>5 else "-"),flush=True)
T=np.array(T); v,l,e,x=T.T
for nm,M in (("proportional to current",np.c_[l]),("current and current x V",np.c_[l,l*v]),("current squared",np.c_[l*l]),("current squared, and x V",np.c_[l*l,l*l*v]),("output level only (cubic)",np.c_[x,x*x,x**3,np.ones(len(x))])):
    p=np.linalg.lstsq(M,e,rcond=None)[0]; print("%-28s rms left %.1f uA of %.1f"%(nm,np.sqrt(((e-M@p)**2).mean()),np.sqrt((e**2).mean())),p)
