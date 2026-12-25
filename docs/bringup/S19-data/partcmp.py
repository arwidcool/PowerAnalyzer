import numpy as np
D={}
for n in("FS3","FS6","FS7"):
    a=np.load(f"D:/pio-build/tmp/parts-{n}.npy"); a[:,0]-=a[0,0]; a=a[(a[:,4]>.9)&(a[:,3]>-2e9)]; D[n]=a
def bins(n):
    a=D[n]; k=(a[:,0]*10).astype(int); m=np.bincount(k); r=[np.bincount(k,a[:,j])/np.maximum(m,1) for j in(1,2,3)]; return np.where(m>20,r[0],np.nan),r[1],r[2]
B={n:bins(n) for n in D}
def lag(x,y):
    a,b=B[x][0],B[y][0]; best=(0,0)
    for l in range(-30,31):
        i=np.arange(100,min(len(a),len(b))-40); s=np.nansum(abs(a[i]-b[i+l])<.02) if (i+l).min()>=0 and (i+l).max()<len(b) else 0
        best=max(best,(s,l))
    return best[1]
for x,y in(("FS3","FS6"),("FS6","FS7")):
    l=lag(x,y); print(x,y,"lag",l); a,b=B[x],B[y]; i=np.arange(40,min(len(a[0]),len(b[0]))-40); j=i+l
    ok=(abs(a[0][i]-b[0][j])<.02)&(a[0][i]>.3)
    for w in(5,10): ok&=(abs(a[0][i]-a[0][i-w])<.02)
    i,j=i[ok],j[ok]; V=a[0][i]; dr=a[1][i]-b[1][j]; dc=a[2][i]-b[2][j]; e=dr+dc
    e1=np.flatnonzero(np.r_[True,(np.diff(i)>3)|(abs(np.diff(V))>.05)]); 
    for p,q in zip(e1,np.r_[e1[1:],len(i)]):
        if q-p>=5: print("  %6.1f s %6.2f V | raw differs %7.1f  correction differs %7.1f  sum %6.1f nA | reading %6.1f / %6.1f"%(i[p]/10,V[p],dr[p:q].mean(),dc[p:q].mean(),e[p:q].mean(),(a[1][i[p:q]]+a[2][i[p:q]]).mean(),(b[1][j[p:q]]+b[2][j[p:q]]).mean()))
    A=np.c_[np.ones(len(V)),V-7]; print("  fit at 7 V + per V: raw %s  correction %s"%tuple(np.round(np.linalg.lstsq(A,z,rcond=None)[0],2) for z in(dr,dc)))
