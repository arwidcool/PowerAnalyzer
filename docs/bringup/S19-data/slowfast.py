# same steps, fast falls (REP5, REP6) against slow falls (FS3..FS9): resting offset per stop, level and slope of each run out
import numpy as np
def stops(n):
    a=np.genfromtxt(f"D:/pio-build/tmp/tx-0220-{n}.csv",delimiter=","); v=a[:,1]; mv=np.flatnonzero(abs(np.diff(v))>.02)+1; mv=mv[np.r_[True,np.diff(mv)>3]]; e=np.r_[mv,len(a)]; L=[]
    for p,q in zip(e[:-1],e[1:]):
        s=a[p+11:q-2]
        if len(s)>=6 and s[:,1].mean()>.3 and (s[:,4]==0).all() and a[p,0]>34: L.append((a[p,0],s[:,1].mean(),s[:,2].mean(),v[p-3]))
    S=np.array(L); S=S[abs(S[:,2])<400]; w=np.ones(len(S)); A=np.c_[w,S[:,1]-7]
    for _ in range(20): z=np.linalg.lstsq(A*w[:,None],S[:,2]*w,rcond=None)[0]; w=np.sqrt(np.minimum(1,20/np.maximum(abs(S[:,2]-A@z),1e-6)))
    return np.c_[S,S[:,2]-A@z]
R={n:stops(n) for n in("REP5","REP6","FS3","FS6","FS7","FS8","FS9")}; N=list(R)
print("correlation of what is left per stop / rms difference nA"); 
for x in N:
    t="%-5s rms %5.1f "%(x,np.sqrt((R[x][:,4]**2).mean()))
    for y in N:
        P=np.array([(p[4],r[4]) for p in R[x] for r in R[y] if abs(p[0]-r[0])<1.2 and abs(p[1]-r[1])<.05])
        t+=" %5.2f/%4.1f(%d)"%(np.corrcoef(P.T)[0,1],np.sqrt(((P[:,0]-P[:,1])**2).mean()),len(P)) if len(P)>4 else "    -     "
    print(t)
m=[(p[0],p[1],p[3],[r[4] for n in N[2:] for r in R[n] if abs(p[0]-r[0])<1.2 and abs(p[1]-r[1])<.05]) for p in R["FS3"]]
print("mean of the slow-fall runs per stop: s, V, V before, nA, sd between runs")
for t,v,b,x in m: print("%6.1f %6.2f %6.2f %6.1f %5.1f (%d)"%(t,v,b,np.mean(x),np.std(x),len(x)))
