# the fast soaking branch from ramps: fastfit.py RAW.npz ...    dq = C dV (lag) + fast branch(es) + the slow ones already known
import sys; sys.path.insert(0,".")
import numpy as np
from edgefit import load,lfilter,T,B,h
def br(u,t): a=1-np.exp(-h/t); y=lfilter([a],[1,-(1-a)],u,zi=[(1-a)*u[0]])[0]; return np.diff(y,prepend=u[0])/h
L=[]
for fn in sys.argv[1:]:
    g,x,b,_=load(fn); n=g["n"]; V=g["V"]; E=np.zeros(n); y=lfilter([1/16],[1,-15/16],x,zi=[15/16*x[0]])[0]; E[b[b<n]]=y[b<n]; E*=1-685e-6; L.append((g,V,E))
def rows(edge,taus,refit):
    X=[];Y=[];K=[]
    for g,V,E in L:
        I,cnt,tot,e=g["I"],g["cnt"],g["tot"],g["e"]; u=V+.03*V*V; slow=[br(u,t) for t in T[:6]]; fast=[br(u,t) for t in taus]
        if edge: d=np.diff(E,prepend=E[0])/h; y=I
        else: d=np.diff(V,prepend=V[0])/h; y=.5*(I+np.r_[I[0],I[:-1]])
        dd=np.r_[0,np.diff(d)]; s=sum(k*q for k,q in zip(B,slow)); mix=((cnt[0]>0)*1+(cnt[1]>0)+(cnt[2]>0))>1
        for j in range(len(e)-1):
            for i in range(e[j]+2,min(e[j]+90,e[j+1])):
                if tot[i]>300 and d[i]>-1 and I[i]>20 and not mix[i] and (edge or not mix[i-1]): X.append([d[i],-dd[i]]+[f[i] for f in fast]); Y.append(y[i]-s[i]); K.append(0 if cnt[0][i] else 1 if cnt[1][i] else 2)
    return np.array(X),np.array(Y),np.array(K)
for edge in(1,0):
  for taus in([],[.002],[.003],[.004],[.005],[.007],[.01],[.002,.007],[.003,.01]):
    X,Y,K=rows(edge,taus,0); w=1/(3+.01*np.abs(Y)); a=np.linalg.lstsq(X*w[:,None],Y*w,rcond=None)[0]; r=Y-X@a
    print("edge" if edge else "mean",taus,f"C {a[0]:.2f} lag {a[1]/a[0]*1e3:+.0f} us fast {a[2:].round(3)} | rms L {r[K==0].std():.1f} M {r[K==1].std():.1f} H {r[K==2].std():.1f} worst {np.abs(r).max():.0f}")
print("--- per range: timing and offset, one C")
for edge in(1,0):
  for taus in([],[.003],[.005]):
    for offs in(0,1):
        X,Y,K=rows(edge,taus,0); Z=[X[:,0]]+[X[:,1]*(K==k) for k in range(3)]+([1.*(K==k) for k in(1,2)] if offs else [])+[X[:,2+i] for i in range(len(taus))]; Z=np.array(Z).T
        w=1/(3+.01*np.abs(Y)); a=np.linalg.lstsq(Z*w[:,None],Y*w,rcond=None)[0]; r=Y-Z@a
        print("edge" if edge else "mean",taus,f"C {a[0]:.2f} lag us {(a[1:4]/a[0]*1e3).round(0)}"+(f" offset uA M {a[4]:+.1f} H {a[5]:+.0f}" if offs else "")+f" fast {a[4+2*offs:].round(2)} | rms L {r[K==0].std():.1f} M {r[K==1].std():.1f} H {r[K==2].std():.1f} worst {np.abs(r).max():.0f}")
