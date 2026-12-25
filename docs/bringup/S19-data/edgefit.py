# Best fixed weights for OUT+ round a window edge, voltage samples only, sum fixed to C. Fitted on some records, scored on others.
import numpy as np
F=39; dt=F*2.56e-3; C=47e-6
def det(y):
    x=np.arange(len(y)); return y-np.polyval(np.polyfit(x,y,1),x)
def load(n):
    m=np.memmap(f"D:/pio-build/raw/raw-{n}-1222.bin",np.uint8,"r"); k=len(m)//6232; I=np.full(k,np.nan); V=np.full(k,np.nan)
    for a in range(0,k,4000):
        b=np.array(m[a*6232:min(k,a+4000)*6232]).reshape(-1,6232); c=b[:,88:4184].copy().view("<u2").astype(float); f=b[:,4184:]; ch=f&7; ok=(f>>4&3)==0
        for w,X,g in ((0,I,9.5367),(3,V,38.147e-6/.153976)):
            q=(ch==w)&ok; s=q.sum(1); X[a:a+len(b)]=np.where(s>900,np.where(q,c,0).sum(1)/np.maximum(s,1),np.nan)*g
    return I,V
L=24; D={}
for n in ("RS1","REP4","REP5","REP6","LV7","LV8"):
    I,V=load(n); k=len(I); mv=np.flatnonzero(~(abs(V[4:]-V[:-4])<.01))+4; e=np.r_[0,mv,k]; S=[]
    for a,b in zip(e[:-1],e[1:]):
        a0=a+1172+L; w=(b-8-L-a0)//F
        if w<12 or not V[a0]>.4: continue
        y=I[a0:a0+w*F].reshape(w,F).mean(1); X=np.array([[V[a0+(j+1)*F+l]-V[a0+j*F+l] for l in range(-L,L)] for j in range(w)])*1e9/dt
        if not (np.isfinite(y).all() and np.isfinite(X).all()): continue
        S.append((V[a0],det(y),np.apply_along_axis(det,0,X)))
    D[n]=S; print(n,"stops",len(S),flush=True)
def sym(X): return X[:,L:]+X[:,:L][:,::-1]      # weight by distance from the edge, both sides equal
def fit(ns,lam):
    A=np.zeros((L,L)); b=np.zeros(L)
    for n in ns:
        for v,y,X in D[n]:
            s=sym(X)/(1+v)**.5; t=y/(1+v)**.5; A+=s.T@s; b+=s.T@t
    d=np.diff(np.eye(L),axis=0); A+=lam*np.trace(A)/L*(d.T@d); o=np.ones(L); Ai=np.linalg.inv(A); w=Ai@b; return w-Ai@o*(o@w-C/2)/(o@Ai@o)
box=lambda g: np.r_[np.ones(g),np.zeros(L-g)]/g*C/2
def score(w,ns): return np.array([(v,det(y-sym(X)@w).std()) for n in ns for v,y,X in D[n]])
G=(("RS1","REP5","LV7"),("REP4","REP6","LV8"))
for tr,te in (G,G[::-1]):
    print("fitted on",tr,"scored on",te)
    W={"raw":np.zeros(L),"box +-2.5 ms":box(1),"box +-10 ms":box(4),"box +-26 ms":box(10)}
    for lam in (.001,.03,1): W["fitted, smooth %g"%lam]=fit(tr,lam)
    for nm,w in W.items():
        r=score(w,te); h=r[:,0]>11; print("  %-20s median %5.1f  90 %% %5.1f  worst %5.1f | over 11 V median %5.1f | weights sum/C %.3f"%(nm,np.median(r[:,1]),np.percentile(r[:,1],90),r[:,1].max(),np.median(r[h,1]),2*w.sum()/C))
    print("  weights, share of C per 2.56 ms from the edge:"," ".join("%.3f"%x for x in W["fitted, smooth 0.03"]/C))
