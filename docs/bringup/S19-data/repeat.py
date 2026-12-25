# the same step list several times: how much of each stop's offset comes back? runs lined up on each other first
import numpy as np
D={}
for f in("FS3","FS6","FS7"):
    a=np.genfromtxt(f"D:/pio-build/tmp/tx-0220-{f}.csv",delimiter=","); v=a[:,1]; mv=np.flatnonzero(abs(np.diff(v))>.02)+1; mv=mv[np.r_[True,np.diff(mv)>3]]; e=np.r_[mv,len(a)]; L=[]
    for p,q in zip(e[:-1],e[1:]):
        s=a[p+11:q-2]
        if len(s)>=6 and s[:,1].mean()>.3 and (s[:,4]==0).all(): L.append((a[p,0],s[:,1].mean(),s[:,2].mean()))
    D[f]=np.array(L)
def pairs(x,y,l): return [(p[2],r[2],p[1],p[0]) for p in D[x] for r in D[y] if abs(p[0]-r[0]-l)<.35 and abs(p[1]-r[1])<.03]
for x,y in(("FS3","FS6"),("FS3","FS7"),("FS6","FS7")):
    l=max(np.arange(-40,40,.1),key=lambda l:len(pairs(x,y,l))); P=np.array(pairs(x,y,l)); P=P[(abs(P[:,:2])<150).all(1)]; d=P[:,0]-P[:,1]; c=d-np.median(d)
    print("%s %s: %d stops in both (shift %.1f s), offset median %.1f / %.1f nA | difference: level %.1f, median %.1f, worst %.1f | less the level: median %.1f, 90%% %.1f, worst %.1f nA | correlation %.2f"%(x,y,len(P),l,np.median(abs(P[:,0])),np.median(abs(P[:,1])),np.median(d),np.median(abs(d)),abs(d).max(),np.median(abs(c)),np.quantile(abs(c),.9),abs(c).max(),np.corrcoef(P[:,:2].T)[0,1]),flush=True)
    if y=="FS7" and x=="FS6":
        for q in P: print("   %6.1f s %6.2f V  FS6 %6.1f  FS7 %6.1f nA  diff %6.1f"%(q[3],q[2],q[0],q[1],q[0]-q[1]))
