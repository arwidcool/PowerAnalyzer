import numpy as np
A={}
for n in ["RZ%d"%k for k in range(1,12)]+["MV6","MV7","MV8","MV9","LV7","LV8","RS1","REP4","REP5","REP6"]:
    a=np.genfromtxt(f"hs-{n}.csv",delimiter=","); t,v,e,c,r=a.T[:5]; e=e/1000; ok=c>30; w=10
    s=np.zeros(len(v)); s[w:-w]=(v[2*w:]-v[:-2*w])/(2*w*1e-4); I=46.1e-3*s   # mA
    k=np.flatnonzero((r[1:]!=2)&(r[:-1]==2))+1; F=[]
    for j in k:
        b=j-1
        while b>0 and r[b]==2: b-=1
        x=np.arange(b+1,j-1); x=x[ok[x]]
        if len(x)<100 or s[x].mean()>-20: continue
        q=x[abs(s[x])<2]; m=np.arange(j+3,min(len(r)-1,j+33)); m=m[(r[m]!=2)&ok[m]]; f=x[s[x]<-20]
        g=(e[f]-I[f]*(61.1-9.87*v[f])).sum(); F.append((e[f].sum(),g,len(f),(e[q].mean()-e[m].mean()) if len(q)>5 and len(m)>5 else np.nan,len(q)))
    F=np.array(F); 
    if len(F)<3: print(n,"too few"); continue
    R=[]
    for i in range(len(F)):
        o=np.delete(np.arange(len(F)),i); o=o[np.isfinite(F[o,3])]; z=np.average(F[o,3],weights=F[o,4]) if len(o) else 0; R.append(z)
    R=np.array(R); A[n]=np.c_[F[:,0]/1000,F[:,1]/1000,(F[:,1]-R*F[:,2])/1000]
    print("%-5s falls %2d | rest offset %5.0f, in falls after gain %5.0f uA | 0.1 s error median uA: now %.0f, gain %.0f, gain+offset %.0f"%(n,len(F),np.nanmean(F[:,3]),(F[:,1]/F[:,2]).mean(),*np.median(abs(A[n]),0)),flush=True)
X=abs(np.concatenate(list(A.values())))
for i,l in enumerate(("now","gain alone","gain + offset from rest")): print("%-24s n %d median %.1f rms %.1f 90 %% %.1f worst %.1f | better %d worse %d by over 1"%(l,len(X),np.median(X[:,i]),np.sqrt((X[:,i]**2).mean()),np.percentile(X[:,i],90),X[:,i].max(),(X[:,i]<X[:,0]-1).sum(),(X[:,i]>X[:,0]+1).sum()))
