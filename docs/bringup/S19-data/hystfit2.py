# final soak fit with hysteresis on all recordings, 5 ms means. Caches the 1 ms data in D:/pio-build/tmp/ms_*.npz
import sys,os,numpy as np
from scipy.optimize import nnls
from scipy.signal import lfilter
src=open("stepsim.py",encoding="utf-8").read().split("X=[]")[0]; h=1e-3; lag=60e-6; C=46.5; P="D:/pio-build/tmp/"
D=[]
for nm in ("new","fit","drop","1512","h1","h2"):
    c=P+f"ms_{nm}.npz"
    if not os.path.exists(c):
        g={}; a=sys.argv; sys.argv=["x",P+f"raw_{nm}.npz"]; exec(src,g); sys.argv=a
        np.savez(c,V=g["V"],I=g["I"],cnt=np.array(g["cnt"][:3]),tot=g["tot"],e=np.array(g["e"]),r0=g["raw0"],Z=-11-np.interp(g["V"],g["T"][:,0],g["T"][:,1])/1e3)
    D.append((nm,dict(np.load(c)))); print("loaded",nm,len(D[-1][1]["V"]),flush=True)
def br(u,T): return np.array([np.diff(lfilter([A],[1,A-1],u,zi=[u[0]*(1-A)])[0],prepend=u[0])/h for A in 1-np.exp(-h/np.array(T))])
def play(V,w):
    p=np.empty(len(V)); x=V[0]
    for i,y in enumerate(V): x=min(max(x,y-w),y+w); p[i]=x
    return p
def cc(V):
    d=np.diff(V,prepend=V[0]); vc=V-d*lag/h; return np.diff(vc,prepend=vc[0])*C/h
sm=lambda x:np.convolve(x,np.ones(9)/9,"same")
def rows():
    for k,(nm,d) in enumerate(D):
        e=d["e"]
        for j in range(len(e)-1):
            s=np.arange(e[j]+30,e[j+1]-3); s=s[(d["tot"][s]>0)&(d["cnt"][0][s]==d["tot"][s])&(d["I"][s]>d["Z"][s]+3)]
            m=len(s)//5
            if m>10: yield k,j,s[:m*5].reshape(m,5)
PL={}
def feats(k,spec,al):
    V=D[k][1]["V"]; o=[]
    for w,T in spec:
        if (k,w) not in PL: PL[k,w]=play(V,w) if w else V
        x=PL[k,w]; o.append(br(x+al*V*0+al*x*x,T))
    return np.vstack(o)
def fit(spec,al):
    nf=sum(len(t) for _,t in spec); Q={k:feats(k,spec,al) for k in range(len(D))}; R=list(rows()); M=[];Y=[]
    for n,(k,j,s) in enumerate(R):
        d=D[k][1]; y=(d["I"]-sm(cc(d["V"])))[s].mean(1); t=s.mean(1)-d["e"][j]; w=1/(.4+np.maximum(0,60-t)*.03); a=np.zeros((len(s),nf+2*len(D))); a[:,:nf]=Q[k][:,s].mean(2).T; a[:,nf+2*k]=1; a[:,nf+2*k+1]=-1; M.append(a*w[:,None]); Y.append(y*w)
    M=np.vstack(M);Y=np.concatenate(Y); x,rn=nnls(M,Y); return rn/np.sqrt(len(Y)),x[:nf],Q,R
def table(x,Q,R,short=False):
    bad=0
    for k,j,s in R:
        nm,d=D[k]; r=d["I"]-sm(cc(d["V"]))-x@Q[k]; e=d["e"]; rest=np.median(r[s[-40:]]); o=[]
        for a,b in ((30,60),(60,100),(100,300),(300,600),(600,1500)):
            q=s.ravel(); q=q[(q>=e[j]+a)&(q<e[j]+b)]; v=np.mean(r[q])-rest if len(q)>4 else np.nan; o.append(v)
        o.append(rest); bad=max(bad,np.nanmax(np.abs(o)))
        if not short: print(f"{nm:5s}{d['V'][e[j]-2]:6.1f} >{d['V'][e[j+1]-5]:6.1f} "+" ".join("     -" if v!=v else f"{v:+6.1f}" for v in o))
    return bad
if __name__=="__main__":
    T1=[.02,.06,.2,.6,2.,6.,20.]; T2=[.02,.06,.2,.6,2.]
    for al in (.015,.03,.05):
        for ws in ((),(.5,),(1,),(2,),(3,),(4,),(.5,2),(1,3),(.5,4)):
            S=[(0,T1)]+[(w,T2) for w in ws]; r,x,Q,R=fit(S,al); print(f"alpha {al} widths {ws} rms {r:.3f} worst {table(x,Q,R,True):.1f}",flush=True)
            if len(ws)==1 and al==.03 and ws[0]==2: keep=(x,Q,R)
    x,Q,R=keep; print([round(v*1000) for v in x]); table(x,Q,R)
