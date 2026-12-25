import numpy as np,sys
n=sys.argv[1]; b=np.fromfile(f"D:/pio-build/raw/raw-{n}.bin",np.uint8,count=6232*40000); k=len(b)//6232; b=b[:k*6232].reshape(k,6232)
F=b[:,4184:].reshape(-1); c=b[:,88:4184].copy().view("<u2").reshape(-1); ch=F&7; st=F>>4&3
# spikes in current samples of MID against the median of their neighbours
for r,nm in((1,"MID"),(2,"HIGH")):
    ix=np.flatnonzero(ch==r); x=c[ix].astype(float)
    med=np.median(np.stack([np.roll(x,s) for s in(-12,-9,-7,-5,5,7,9,12)]),0); d=x-med
    big=np.flatnonzero(abs(d)>600); big=big[(big>50)&(big<len(x)-50)]; first=big[np.r_[True,np.diff(big)>6]] if len(big) else big
    print(n,nm,"samples",len(ix),"spikes",len(first),"kept in the average %.0f%%"%(100*(st[ix[big]]==0).mean() if len(big) else 0))
    if len(first)<5: continue
    gap=np.diff(ix[first]); print("  gaps between, slots:",np.unique(gap[gap<400],return_counts=True)[0][:12],np.unique(gap[gap<400],return_counts=True)[1][:12])
    P=np.array([d[p-4:p+10] for p in first]); S=np.array([st[ix[p-4:p+10]] for p in first]); contiguous=np.array([ix[p+9]-ix[p-4]<40 for p in first])
    P=P[contiguous];S=S[contiguous]; print("  jump, codes, mean by sample from the first:"," ".join("%.0f"%v for v in P.mean(0))); print("  % dropped                                 "," ".join("%.0f"%v for v in (S!=0).mean(0)*100))
    print("  positive %.0f %% of spikes; size median %.0f, 90 %% %.0f"%(100*(P[:,4]>0).mean(),np.median(abs(P[:,4])),np.percentile(abs(P[:,4]),90)))
    for p in first[len(first)//2:len(first)//2+4]:
        a=ix[p]; print("   slots:"," ".join("%d%s%d%s"%(t-a,"LMHV4"[min(ch[t],4)],c[t],"*" if st[t] else "") for t in range(a-6,a+14)))
