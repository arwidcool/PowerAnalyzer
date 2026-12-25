import numpy as np,sys
def st(f):
    a=np.genfromtxt(f,delimiter=","); v=a[:,1]; mv=np.flatnonzero(abs(np.diff(v))>.05)+1; mv=mv[np.r_[True,np.diff(mv)>5]]; e=np.r_[mv,len(a)]; o=[]
    for p,q in zip(e[:-1],e[1:]):
        if q-p>12 and p>3 and v[p+8]>.3 and v[p-2]>.3: o.append((v[p+8]-v[p-2],np.nanmax(abs(a[p-1:p+2,2]))/1e3,np.nanmean(a[p+9:q-1,2]),np.nanstd(a[p+9:q-1,2]),(np.nan_to_num(a[p-1:p+2,2]).sum())*.1/1e3))
    return np.array(o)
A=[];B=[]
for n in sys.argv[2:]:
    x=st(f"tx-new-{n}.csv"); y=st(f"{sys.argv[1]}-{n}.csv"); 
    if len(x)!=len(y): print(n,"count",len(x),len(y)); continue
    A.append(x);B.append(y); f=x[:,0]<0
    print("%-5s rises max0.1s med %.1f>%.1f worst %.0f>%.0f | falls med %.1f>%.1f worst %.0f>%.0f uA | rest med %.0f>%.0f noise %.0f>%.0f nA"%(n,np.median(x[~f,1]),np.median(y[~f,1]),x[~f,1].max(),y[~f,1].max(),np.median(x[f,1]),np.median(y[f,1]),x[f,1].max(),y[f,1].max(),np.median(abs(x[:,2])),np.median(abs(y[:,2])),np.median(x[:,3]),np.median(y[:,3])))
A=np.concatenate(A);B=np.concatenate(B)
for nm,q in(("rises",A[:,0]>0),("falls <1.3 V",(A[:,0]<0)&(A[:,0]>-1.3)),("falls >1.3 V",A[:,0]<-1.3),("all",A[:,0]!=0)):
    print("%-13s n %d median %.1f > %.1f  90%% %.1f > %.1f  worst %.1f > %.1f uA, better %d worse %d (by over 1 uA)"%(nm,q.sum(),*[g(x[q,1]) for g in(np.median,lambda z:np.percentile(z,90),np.max) for x in(A,B)],(B[q,1]<A[q,1]-1).sum(),(B[q,1]>A[q,1]+1).sum()))
