# MID in falls: error law fitted on some records, scored on the others. Zero taken per record and voltage from its own points near 0 mA.
import numpy as np
A=np.load("D:/pio-build/tmp/level.npy"); K=1/(25*38.147*.992929e-3); names="REP4 REP5 REP6 LV7 LV8 MV6 MV7 MV8 MV9 RS1".split(); D=[]
for r in range(10):
    a=A[A[:,3]==r]
    for v0 in range(0,15):
        g=(a[:,0]>=v0)&(a[:,0]<v0+1); z=g&(abs(a[:,1])<60); q=g&(a[:,1]<-60)
        if z.sum()>4 and q.sum()>4: x0=np.median(a[z,2]); D.append(np.c_[np.full(q.sum(),r),a[q,0],a[q,1],(a[q,2]-K*a[q,1]-x0)/K])
D=np.concatenate(D); r,v,i,e=D.T; print("points",len(D)); h=np.clip(-i-300,0,None)
S={"nothing":np.zeros((len(D),1)),"i, i x V":np.c_[i,i*v],"i2, i2 x V":np.c_[i*i,i*i*v],"over 0.3 mA: h, h x V":np.c_[h,h*v]}
for tr,te,l in ((np.isin(r,(0,2,3,5,7)),np.isin(r,(1,4,6,8,9)),"fit on REP4 REP6 LV7 MV6 MV8, scored on the rest"),(np.isin(r,(1,4,6,8,9)),np.isin(r,(0,2,3,5,7)),"the other way round")):
    print(l,"train",tr.sum(),"test",te.sum())
    for n,M in S.items():
        p=np.linalg.lstsq(M[tr],e[tr],rcond=None)[0]; d=e[te]-M[te]@p; b=e[te]; w=r[te]
        print("  %-22s median %.1f rms %.1f 90 %% %.1f | by record median:"%(n,np.median(abs(d)),np.sqrt((d**2).mean()),np.percentile(abs(d),90))," ".join("%s %.0f"%(names[int(k)],np.median(abs(d[w==k]))) for k in np.unique(w)),"|",np.array2string(p,precision=6))
