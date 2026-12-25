# what the model leaves at rest: fitted with extra terms on one step list, scored on the other (slow falls only). Level and slope of each run out on both sides.
import numpy as np
TAU=(.1,.3,1,3,10,30,100,300); G={"FS":("FS3","FS6","FS7","FS8","FS9"),"FL":("FL7","FL8")}
def load(n):
    a=np.genfromtxt(f"D:/pio-build/tmp/tx-0220-{n}.csv",delimiter=","); v=a[:,1]; k=len(a); X=np.zeros((k,len(TAU)))
    for j,tau in enumerate(TAU):
        y=v[0]; q=np.exp(-.1/tau)
        for i in range(k): X[i,j]=(v[i]-y)/tau*1000; y=v[i]+(y-v[i])*q
    ch=np.r_[False,abs(np.diff(v))>.01]; age=np.zeros(k); st=np.zeros(k,int); l=0; s=0; prev=np.zeros(k); pv=v[0]
    for i in range(k):
        if ch[i]:
            if i-l>2: pv=v[max(i-2,0)]
            l=i; s+=1
        age[i]=(i-l)*.1; st[i]=s; prev[i]=pv
    ok=(age>=1)&(v>.4)&(a[:,4]==0)&np.isfinite(a[:,2])&(abs(a[:,2])<400)&(a[:,0]>34); ok[:-1]&=age[1:]>=1
    return dict(v=v[ok],age=age[ok],y=a[ok,2],X=X[ok],st=st[ok],prev=prev[ok],t=a[ok,0])
D={n:load(n) for g in G.values() for n in g}
KIND={"branches":lambda d:d["X"],"branches x V":lambda d:np.c_[d["X"],d["X"]*(d["v"][:,None]-7)/7],
 "rise and fall apart":lambda d:np.c_[np.maximum(d["X"],0),np.minimum(d["X"],0)],
 "apart, x V":lambda d:np.c_[np.maximum(d["X"],0),np.minimum(d["X"],0),np.maximum(d["X"],0)*(d["v"][:,None]-7)/7,np.minimum(d["X"],0)*(d["v"][:,None]-7)/7],
 "square root":lambda d:np.c_[d["X"],np.sign(d["X"])*np.sqrt(abs(d["X"]))]}
def line(d,r):
    A=np.c_[np.ones(len(r)),d["v"]-7]; w=np.ones(len(r))
    for _ in range(15): z=np.linalg.lstsq(A*w[:,None],r*w,rcond=None)[0]; w=np.sqrt(np.minimum(1,20/np.maximum(abs(r-A@z),1e-6)))
    return r-A@z
def score(ns,W,K):
    o=[]
    for n in ns:
        d=D[n]; r=line(d,d["y"]-(K(d)@W if W is not None else 0))
        for u in np.unique(d["st"]):
            h=d["st"]==u
            if h.sum()>5: o.append(r[h].mean())
    return np.array(o)
def fit(ns,K,ridge):
    A=0;b=0
    for n in ns:
        d=D[n]; Z=np.c_[K(d)]; L=np.c_[np.ones(len(d["y"])),d["v"]-7]; y=d["y"]; r=line(d,y); w=np.sqrt(np.minimum(1,30/np.maximum(abs(r),1)))[:,None]; Q,_=np.linalg.qr(L*w); Zw=Z*w; yw=y*w[:,0]; Zw=Zw-Q@(Q.T@Zw); yw=yw-Q@(Q.T@yw); A=A+Zw.T@Zw/len(ns); b=b+Zw.T@yw/len(ns)
    return np.linalg.solve(A+np.diag(np.diag(A)+1e-9)*ridge,b)
f=lambda x:"median %5.1f 90%% %5.1f worst %5.1f rms %5.1f (%d)"%(np.median(abs(x)),np.quantile(abs(x),.9),abs(x).max(),np.sqrt((x**2).mean()),len(x))
for tr,te in(("FS","FL"),("FL","FS")):
    print(f"fit on {tr}, scored on {te}:"); print("  %-20s %s"%("now",f(score(G[te],None,None))))
    for k,K in KIND.items():
        for ridge in(.02,.3): W=fit(G[tr],K,ridge); print("  %-20s ridge %.2f unseen %s | seen %s"%(k,ridge,f(score(G[te],W,K)),f(score(G[tr],W,K))),flush=True)
d=D["FL7"]; e=D["FL8"]; print("largest stops: run, s, V, V before, length s, nA in thirds of the stop")
for n in("FS9","FL7","FL8"):
    d=D[n]; r=line(d,d["y"]); L=[]
    for u in np.unique(d["st"]):
        h=np.flatnonzero(d["st"]==u)
        if len(h)>5: q=np.array_split(r[h],3); L.append((abs(r[h].mean()),d["t"][h[0]],d["v"][h[0]],d["prev"][h[0]],len(h)/10,*[x.mean() for x in q]))
    for l in sorted(L,reverse=True)[:7]: print("  %s %6.1f %6.2f %6.2f %5.1f  %6.1f %6.1f %6.1f"%(n,*l[1:]))
