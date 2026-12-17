# soak model with hysteresis (backlash of half width w) : hystfit.py RAW.npz ...
import sys,numpy as np
from scipy.signal import lfilter
src=open("soakres.py",encoding="utf-8").read().split('print("ms after the step"')[0]; exec(src)
def branchu(u,T):
    out=[]
    for t in T:
        A=1-np.exp(-h/t); v=lfilter([A],[1,-(1-A)],u,zi=[u[0]*(1-A)])[0]; out.append(np.diff(v,prepend=v[0])/h)
    return np.array(out)
def play(V,w):
    p=np.empty(len(V)); x=V[0]
    for i,y in enumerate(V): x=min(max(x,y-w),y+w); p[i]=x
    return p
def feats(V,spec): return np.vstack([branchu(play(V,w) if w else V+al*V*V,T) for w,T in spec])
def fit(spec,verbose=True):
    R=[];Y=[];nf=sum(len(t) for _,t in spec)
    for nm,V,I,cnt,tot,e,n,Z in D:
        q=feats(V,spec); cc=smooth(ccur(V))
        for j in range(len(e)-1):
            s=np.arange(e[j]+35,e[j+1]); s=s[(tot[s]>0)&(cnt[0][s]==tot[s])&(I[s]>Z[s]+3)]
            if len(s)<50: continue
            w=1/(1.5+np.abs(I[s]-np.median(I[s[-200:]]))*.03); R.append((q[:,s]*w).T); Y.append(((I-cc)[s]*w,w))
    N=len(R); M=np.zeros((sum(len(y[0]) for y in Y),nf+2*N)); r=0
    for i,(a,(y,w)) in enumerate(zip(R,Y)): M[r:r+len(y),:nf]=a; M[r:r+len(y),nf+2*i]=w; M[r:r+len(y),nf+2*i+1]=-w; r+=len(y)
    x,rn=nnls(M,np.concatenate([y[0] for y in Y])); return rn/np.sqrt(len(M)),x[:nf]
if __name__=="__main__":
    T1=[.01,.03,.1,.3,1.,3.,10.]
    for al in (0,.03):
        print("alpha",al,"no play",round(fit([(0,T1)])[0],3),flush=True)
        for w in (.3,.6,1,1.5,2,3):
            r,x=fit([(0,T1),(w,T1)]); print("  width",w,"rms",round(r,3),"straight",[round(v*1000) for v in x[:7]],"play",[round(v*1000) for v in x[7:]],flush=True)
        S=[(0,T1),(.5,T1),(1.5,T1),(3,T1)]; r,x=fit(S); print("  three widths rms",round(r,3),[[round(v*1000) for v in x[k:k+7]] for k in range(0,28,7)],flush=True)
        table(lambda V,I: I-smooth(ccur(V))-np.tensordot(x,feats(V,S),1))
