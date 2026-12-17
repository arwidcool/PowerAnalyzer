# what the capacitor model leaves over, per step and time after the step, and a refit on the unclipped milliseconds: soakres.py RAW.npz ...
import sys,numpy as np
from scipy.optimize import nnls
src=open("stepsim.py",encoding="utf-8").read().split("X=[]")[0]; h=1e-3; lag=60e-6; C=46.5
T=[.005,.01,.02,.04,.1,.3,1.,3.,10.,30.]; B0=dict(zip([.02,.06,.2,.6,2.,6.],[.390,.486,.491,.577,.279,.789]))
D=[]
for fn in sys.argv[1:]:
    g={}; a=sys.argv; sys.argv=["x",fn]; exec(src,g); sys.argv=a
    V,I,cnt,tot,e=g["V"],g["I"],g["cnt"],g["tot"],g["e"]; n=len(V); Z=-11-np.interp(V,g["T"][:,0],g["T"][:,1])/1e3
    D.append((fn.split("/")[-1],V,I,cnt,tot,e,n,Z))
def branch(V,T,al):
    u=V+al*V*V; q=np.zeros((len(T),len(V)))
    for k,t in enumerate(T):
        v=u[0]; A=1-np.exp(-h/t); o=q[k]
        for i in range(1,len(u)): d=(u[i]-v)*A; v+=d; o[i]=d/h
    return q
def ccur(V):
    d=np.diff(V,prepend=V[0]); vc=V-d*lag/h; return np.diff(vc,prepend=vc[0])*C/h
W=[(30,60),(60,100),(100,200),(200,400),(400,1000),(1000,1900)]
def table(f):
    for nm,V,I,cnt,tot,e,n,Z in D:
        r=f(V,I)
        for j in range(len(e)-1):
            end=e[j+1]; rest=np.median(r[end-300:end]); o=[]
            for a,b in W:
                s=np.arange(e[j]+a,min(e[j]+b,end)); s=s[(tot[s]>0)&(cnt[0][s]==tot[s])&(I[s]>Z[s]+3)] if len(s) else s; o.append(f"{np.median(r[s])-rest:+7.1f}" if len(s)>5 else "      -")
            print(f"{nm:14s} {V[e[j]-2]:5.1f} > {V[end-5]:5.1f}",*o,flush=True)
def smooth(x): return np.convolve(x,np.ones(9)/9,"same")
print("ms after the step",W); table(lambda V,I: I-smooth(ccur(V))-np.tensordot(list(B0.values()),branch(V,list(B0),.03),1))
best=None
for al in (0,.01,.03,.06,.1):
    R=[];Y=[];
    for nm,V,I,cnt,tot,e,n,Z in D:
        q=branch(V,T,al); cc=smooth(ccur(V)); 
        for j in range(len(e)-1):
            s=np.arange(e[j]+35,e[j+1]); s=s[(tot[s]>0)&(cnt[0][s]==tot[s])&(I[s]>Z[s]+3)]
            if len(s)<50: continue
            w=1/(2+np.abs(I[s]-np.median(I[s[-200:]]))*.05); ext=np.zeros((len(s),2)); ext[:,0]=1; ext[:,1]=-1
            R.append(np.hstack([q[:,s].T,ext])*w[:,None]); Y.append((I-cc)[s]*w)
    N=len(R); M=np.zeros((sum(map(len,Y)),len(T)+2*N)); r=0
    for i,(a,y) in enumerate(zip(R,Y)): M[r:r+len(y),:len(T)]=a[:,:len(T)]; M[r:r+len(y),len(T)+2*i:len(T)+2*i+2]=a[:,len(T):]; r+=len(y)
    x,rn=nnls(M,np.concatenate(Y)); print("alpha",al,"rms",round(rn/np.sqrt(len(M)),3),"nF",[round(v*1000) for v in x[:len(T)]],flush=True)
    if best is None or rn<best[0]: best=(rn,al,x[:len(T)])
_,al,x=best; print("best alpha",al); table(lambda V,I: I-smooth(ccur(V))-np.tensordot(x,branch(V,T,al),1))
