# Error left at rest by the app, explained by extra slow capacitor branches (voltage history only). Fitted on some start-ups, scored on others.
import numpy as np
TAU=(.3,1,3,10,30,100,300); GR={"A":("RZ1","RZ2","RZ3","REP4","LV7"),"B":("RZ4","RZ5","RZ6","REP5","LV8"),"C":("RZ7","RZ8","RZ9","RZ10","REP6"),"D":("RZ11","RZ12","REP1","REP2","RS1")}
D={}
for g,ns in GR.items():
    for n in ns:
        a=np.genfromtxt(f"D:/pio-build/tmp/tx-new-{n}.csv",delimiter=","); v=a[:,1]; k=len(a); X=np.zeros((k,len(TAU)))
        for j,tau in enumerate(TAU):
            y=v[0]; q=np.exp(-.1/tau)
            for i in range(k): X[i,j]=(v[i]-y)/tau*1000; y=v[i]+(y-v[i])*q     # nA per nF of branch, mV/s
        mv=np.flatnonzero(abs(np.diff(v))>.01)+1; age=np.full(k,1e9); last=-10**9; m=set(mv.tolist())
        for i in range(k):
            if i in m: last=i
            age[i]=(i-last)*.1
        ok=(age>=1)&(age<1e6)&(v>.4)&(a[:,4]==0)&np.isfinite(a[:,2])&(abs(a[:,2])<3000)
        ok[:-1]&=age[1:]>=1; D[n]=(v[ok],age[ok],a[ok,2],X[ok])
        if n in ("RZ1","REP4"): print(n,"rows",ok.sum(),"of",k)
def F(n,kind):
    v,age,y,X=D[n]; return X if kind=="branches" else np.c_[X,X*(v[:,None]-7)/7]
def score(ns,W,kind):
    o=[]
    for n in ns:
        v,age,y,X=D[n]; r=y-(F(n,kind)@W if W is not None else 0)
        for lo,hi in ((1,3),(3,1e5)):
            g=(age>=lo)&(age<hi)
            # one value per stop: mean over it
            s=np.r_[0,np.cumsum(np.diff(age)<0)]; 
            for u in np.unique(s[g]):
                h=g&(s==u)
                if h.sum()>8: o.append((lo,n,r[h].mean()))
    return o
def show(o,lab):
    t="  %-26s"%lab
    for lo in (1,3):
        x=np.array([q[2] for q in o if q[0]==lo]); d=[]
        for n in {q[1] for q in o}: z=np.array([q[2] for q in o if q[0]==lo and q[1]==n]); d+=list(z-np.median(z)) if len(z) else []
        t+=" | from %d s: median %5.1f 90 %% %5.1f worst %5.0f, level of run out %5.1f"%(lo,np.median(abs(x)),np.percentile(abs(x),90),abs(x).max(),np.median(np.abs(d)))
    print(t,flush=True)
keep={}
for te in GR:
    tr=[n for g in GR if g!=te for n in GR[g]]; print("scored on",GR[te]); o0=score(GR[te],None,"branches"); show(o0,"now"); keep.setdefault("now",[]).extend(o0)
    for kind in ("branches","branches, and x V"):
        A=b=0
        for n in tr:
            Z=F(n,kind); y=D[n][2]; w=np.minimum(1,60/np.maximum(abs(y-np.median(y)),1)); Z1=np.c_[Z,np.ones(len(y))]
            c=(w[:,None]*Z1); Zc=Z-(w@Z)/w.sum(); yc=y-(w@y)/w.sum(); A=A+(Zc*w[:,None]).T@Zc; b=b+(Zc*w[:,None]).T@yc
        W=np.linalg.solve(A+np.diag(np.diag(A))*.02,b); o=score(GR[te],W,kind); show(o,kind); keep.setdefault(kind,[]).extend(o)
        if kind=="branches": print("     nF per branch",dict(zip(TAU,np.round(W,1))))
print("ALL, each record unseen by its fit")
for k,o in keep.items(): show(o,k)
a=np.array([q[2] for q in keep["now"]])
for k in list(keep)[1:]: b=np.array([q[2] for q in keep[k]]); print(k,": better by over 2 nA",(abs(b)<abs(a)-2).sum(),"worse",(abs(b)>abs(a)+2).sum())
