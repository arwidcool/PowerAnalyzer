import numpy as np
L=[-240,-188,-184,-232,-223,-178,-130,-105,-77,-137,-189]; M=[]
for i in range(1,12):
    a=np.genfromtxt(f"D:/pio-build/tmp/hs-RZ{i}.csv",delimiter=","); t,v,e,c,r=a.T[:5]; e=e/1000; ok=c>30
    k=np.flatnonzero((r[1:]!=2)&(r[:-1]==2))+1; k=k[np.r_[True,np.diff(k)>200]]; O=[]
    for j in k:
        b=j-1
        while b>0 and r[b]==2: b-=1
        x=np.arange(b+1,j-1); x=x[ok[x]]
        s=np.array([(v[min(q+10,len(v)-1)]-v[max(q-10,0)])/2e-3 for q in x]) if len(x) else np.array([])
        q=x[abs(s)<2] if len(x) else x; m=np.arange(j+3,min(len(r)-1,j+33)); m=m[(r[m]!=2)&ok[m]]
        O.append((t[j],v[j],len(x)/10,len(q)/10,e[q].mean() if len(q)>5 else np.nan,e[m].mean() if len(m)>5 else np.nan,s[-1] if len(s) else np.nan))
    O=np.array(O); d=O[:,4]-O[:,5]; M.append(np.nanmean(d) if np.isfinite(d).any() else np.nan)
    print("RZ%-2d in falls %5d | at rest in HIGH minus next range: mean %.0f uA |"%(i,L[i-1],M[-1])," ".join("%.1fV %.0fms/%.0f:%.0f"%(o[1],o[2],o[3],y) for o,y in zip(O,d)),flush=True)
    if i==1: print("   slope at the last HIGH sample V/s"," ".join("%.0f"%x for x in O[:,6]),"| next range reads uA"," ".join("%.1f"%x for x in O[:,5]))
M=np.array(M); g=np.isfinite(M)
if g.sum()>2: print("correlation over runs %.2f, n %d"%(np.corrcoef(M[g],np.array(L)[g])[0,1],g.sum()))
