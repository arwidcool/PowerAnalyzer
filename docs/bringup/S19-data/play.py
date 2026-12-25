# hysteresis terms (play operators of several widths, each followed by lags) on what is left at rest; every step list scored by a fit that never saw it
import numpy as np,os,sys
G={"repeat list":("REP4","REP5","FS3","FS6","FS7","FS8","FS9"),"stairs 0.4 V":("FL7","FL8","LV7","LV8"),"RZ":("RZ1","RZ4","RZ7","RZ10","RZ11","RZ12","RZ14"),"MV":("MV6","MV7","MV8","MV9"),"HO":("HO1","HO2"),"FS4/FS5":("FS4","FS5"),"RS1":("RS1",)}
TAU=(1,3,10,30,100); H=(.2,.5,1,2,4,8)
def lag(x,tau):
    y=x[0]; q=np.exp(-.1/tau); o=np.zeros(len(x))
    for i in range(len(x)): o[i]=(x[i]-y)/tau*1000; y=x[i]+(y-x[i])*q
    return o
def play(v,h):
    p=v[0]; o=np.zeros(len(v))
    for i,x in enumerate(v): p=min(max(p,x-h/2),x+h/2); o[i]=p
    return o
def load(n):
    f=f"D:/pio-build/tmp/tx-0220-{n}.csv"; f=f if os.path.exists(f) else f"D:/pio-build/tmp/tx-new-{n}.csv"
    a=np.genfromtxt(f,delimiter=","); v=a[:,1]; k=len(a)
    P=np.array([lag(v,t) for t in TAU]).T; Y=np.array([lag(play(v,h),t) for h in H for t in TAU]).T
    ch=np.r_[False,abs(np.diff(v))>.01]; age=np.zeros(k); st=np.cumsum(ch); l=0
    for i in range(k):
        if ch[i]: l=i
        age[i]=(i-l)*.1
    ok=(age>=1)&(v>.4)&(a[:,4]==0)&np.isfinite(a[:,2])&(abs(a[:,2])<400)&(a[:,0]>8); ok[:-1]&=age[1:]>=1
    return dict(v=v[ok],y=a[ok,2],P=P[ok],Y=Y[ok],st=st[ok])
D={n:load(n) for g in G.values() for n in g}; D={n:d for n,d in D.items() if len(d["y"])>40}
G={g:[n for n in ns if n in D] for g,ns in G.items()}; print({g:len(ns) for g,ns in G.items()})
def basis(d): return np.c_[np.ones(len(d["y"])),d["v"]-7]
def line(d,r):
    A=basis(d); w=np.ones(len(r))
    for _ in range(15): z=np.linalg.lstsq(A*w[:,None],r*w,rcond=None)[0]; w=np.sqrt(np.minimum(1,20/np.maximum(abs(r-A@z),1e-6)))
    return r-A@z
def score(ns,W,K,own):
    o=[]
    for n in ns:
        d=D[n]; r=d["y"]-(K(d)@W if W is not None else 0); r=line(d,r) if own else r-np.median(r)
        for u in np.unique(d["st"]):
            h=d["st"]==u
            if h.sum()>5: o.append(r[h].mean())
    return np.array(o)
def fit(gs,K,ridge):
    A=0;b=0
    for g in gs:
        for n in G[g]:
            d=D[n]; Z=K(d); r=line(d,d["y"]); w=np.sqrt(np.minimum(1,30/np.maximum(abs(r),1))); Q,_=np.linalg.qr(basis(d)*w[:,None]); Zw=Z*w[:,None]; yw=d["y"]*w; Zw=Zw-Q@(Q.T@Zw); yw=yw-Q@(Q.T@yw); c=1/len(G[g])/len(yw); A=A+c*Zw.T@Zw; b=b+c*Zw.T@yw
    return np.linalg.solve(A+np.diag(np.diag(A)+1e-12)*ridge,b)
KIND={"plain branches":lambda d:d["P"],"hysteresis":lambda d:np.c_[d["P"],d["Y"]]}
f=lambda x:"med %5.1f 90%% %5.1f worst %5.0f rms %5.1f"%(np.median(abs(x)),np.quantile(abs(x),.9),abs(x).max(),np.sqrt((x**2).mean()))
ALL={}
for te in G:
    if not G[te]: continue
    o=score(G[te],None,None,True); print("%-13s %3d stops  now            %s"%(te,len(o),f(o))); ALL.setdefault("now",[]).append(o)
    for k,K in KIND.items():
        for ri in(.03,.3,3): W=fit([g for g in G if g!=te and G[g]],K,ri); o=score(G[te],W,K,True); print("%-13s %3d        %-14s ridge %-4s %s"%("",len(o),k,ri,f(o)),flush=True); ALL.setdefault(f"{k} {ri}",[]).append(o)
print("ALL lists, each unseen")
n0=np.abs(np.concatenate(ALL["now"]))
for k,o in ALL.items(): x=np.concatenate(o); print("  %-20s %s | better/worse by over 2 nA %d/%d"%(k,f(x),(abs(x)<n0-2).sum(),(abs(x)>n0+2).sum()))
