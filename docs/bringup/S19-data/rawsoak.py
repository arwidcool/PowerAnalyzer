# soaking fit over raw recordings (first seconds) and capsoak runs (a minute): branches follow V + b V^2
#   rawsoak.py RAW.npz ... CAPSOAK.csv ...      columns of the csv: t, set, V, uA
import sys,numpy as np
from scipy.signal import lfilter
from scipy.optimize import nnls
T=[.02,.06,.2,.6,2.,6.,20.]; h=1e-3; src=open("stepsim.py",encoding="utf-8").read().split("X=[]")[0]; S=[]
for fn in sys.argv[1:]:
    if fn.endswith("npz"):
        g={}; sys.argv=["x",fn]; exec(src,g); q=(np.abs(g["dV"])<2e-4)&~((g["cnt"][0]>0)&(g["raw0"]<-11.5))&(g["cnt"][0]==g["tot"])&(g["tot"]>0); e=g["e"]
        for j in range(len(e)-1): q[max(e[j]-2,0):e[j]+(50 if j else 0)]=False
        q[:100]=False; S.append((fn,np.arange(g["n"])*h,g["V"],g["Im"],q,1.))
    else:
        ev=[];D=[]
        for l in open(fn):
            if l[0]=="#": a=l.split(); ev.append(float(a[1]))
            elif l.strip(): D.append([float(x) for x in l.split(",")])
        D=np.array(D); t,V,y=D[:,0],D[:,2],D[:,3]; q=np.abs(np.diff(V,prepend=V[0]))<.004
        for x in ev: q[(t>x-.2)&(t<x+1.)]=False
        for i in range(3,len(y)):
            if y[i]<-3 and np.ptp(y[i-3:i+1])<.05: q[i-3:i+1]=False
        if len(ev)>1: q[t>ev[-1]]=False if D[-1,1]==0 else q[t>ev[-1]]
        S.append((fn,t,V,y,q,1.5))
def basis(t,V,b):
    u=V+b*V*V; X=np.zeros((len(t),len(T)))
    for k,tau in enumerate(T):
        v=u[0]
        for i in range(1,len(t)): d=t[i]-t[i-1]; a=np.exp(-d/tau); s=(u[i]-u[i-1])/d; v0=v; v=u[i]-s*tau+(v0-u[i-1]+s*tau)*a; X[i,k]=(v-v0)/d
    return X
best=None
for b in(0,.03,.04):
    A=[];Y=[];W=[]; B=[basis(t,V,b) for _,t,V,_,_,_ in S]
    for i,(s,X) in enumerate(zip(S,B)):
        o=np.zeros((len(X),2*len(S))); o[:,2*i]=1; o[:,2*i+1]=-1; q=s[4]; A.append(np.c_[X,o][q]); Y.append(s[3][q]); W.append(s[5]/(1+.05*np.abs(s[3][q])))
    A=np.concatenate(A);Y=np.concatenate(Y);W=np.concatenate(W); C=nnls(A*W[:,None],Y*W,maxiter=20000)[0]; r=(Y-A@C)*W
    print(f"b {b:.2f} rms {r.std():.4f}  nF",(C[:7]*1e3).round().astype(int),"  per file",*[f"{(s[3]-X@C[:7]-C[7+2*i]+C[8+2*i])[s[4]].std():.2f}" for i,(s,X) in enumerate(zip(S,B))])
