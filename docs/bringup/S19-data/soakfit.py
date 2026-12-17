# joint fit: shown current = table delta g(V) + sum_k C_k (V - v_k)/tau_k. soakfit.py stair.txt
import sys,numpy as np
d=np.loadtxt(sys.argv[1]); t,sv,V,I=d[:,0],d[:,1],d[:,2],d[:,3]
T=[0.3,1,3,10,30,100]
X=[]
for tau in T:
    v=np.empty_like(V); v[0]=V[0]
    for i in range(1,len(V)): a=1-np.exp(-(t[i]-t[i-1])/tau); v[i]=v[i-1]+a*(V[i]-v[i-1])
    X.append((V-v)/tau)
K=[0.5,1,2,3,5,8,10,12,15.2]
for j,k in enumerate(K):   # hat functions
    lo=K[j-1] if j else k-1; hi=K[j+1] if j<len(K)-1 else k+1
    X.append(np.clip(np.minimum((V-lo)/(k-lo),(hi-V)/(hi-k)),0,1))
X=np.array(X).T
st=np.r_[0,np.flatnonzero(np.diff(sv))+1]; since=np.zeros_like(t)
for a in st: since[a:]=t[a:]-t[a]
m=since>0.4
b,*_=np.linalg.lstsq(X[m],I[m],rcond=None)
r=I-X@b
print("tau s   C nF:", ", ".join(f"{tau}:{c:+.2f}" for tau,c in zip(T,b[:6])))
print("table delta nA:", ", ".join(f"{k}:{c:+.0f}" for k,c in zip(K,b[6:])))
print(f"before: rms {I[m].std():.1f} nA; after: rms {r[m].std():.1f} nA")
for a,e in zip(st,list(st[1:])+[len(t)]):
    w=slice(max(a,e-15),e); print(f"  {sv[a]:5.2f} V: last 3 s mean before {I[w].mean():+7.1f}, after fit {r[w].mean():+7.1f} nA")
np.savetxt(sys.argv[1].replace(".txt","-fit.txt"),b)
