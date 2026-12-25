import numpy as np
exec(open("D:/pio-build/tmp/gfit.py").read().split("D={n")[0])
Z=[]
for n in ("HZ1","HZ2"):   # HIGH at rest, forced: one point per stop
    a=np.genfromtxt(f"D:/pio-build/tmp/ms-{n}.csv",delimiter=","); t,v,e,c,r=a.T[:5]; s=np.zeros(len(v)); s[1:-1]=(v[2:]-v[:-2])/2*1000
    q=np.convolve(abs(s)>15,np.ones(301),"same")==0; k=np.flatnonzero(q&(r==2)&(v>.3)); 
    for g in np.split(k,np.flatnonzero(np.diff(k)>50)+1):
        if len(g)>300: Z.append((v[g].mean(),e[g].mean()/1000))
Z=np.array(Z); vb=np.unique(np.round(Z[:,0]*2)/2); zb=np.array([Z[np.round(Z[:,0]*2)/2==b,1].mean() for b in vb]); sb=[np.ptp(Z[np.round(Z[:,0]*2)/2==b,1]) for b in vb]
print("HIGH zero:"," ".join("%.1f:%.0f(%.0f)"%x for x in zip(vb,zb,sb)))
R=np.vstack([load(n) for n in ("HZ1","HZ2")]); m=R[:,1]<0; A=np.c_[R[m,1],R[m,1]*R[m,0]]; p=np.linalg.lstsq(A,R[m,2],rcond=None)[0]; print("gain law, uA/mA: %.1f %+.2f V"%tuple(p))
F=np.load("D:/pio-build/tmp/falls.npy"); f,v,e=F[:,1],F[:,3],F[:,6]; I=46.1e-3*F[:,5]; z=np.interp(v,vb,zb); g=I*(p[0]+p[1]*v)
def show(n,x):
    j=np.unique(f); k=np.array([x[f==a].mean() for a in j]); ln=np.array([(f==a).sum() for a in j]); q=k*ln/100
    print("%-10s 1 ms rms %3.0f mean %4.0f | mean of a fall: median %3.0f worst %3.0f | in 0.1 s: median %5.1f 90%% %5.1f worst %5.1f uA | by V "%(n,np.sqrt((x**2).mean()),x.mean(),np.median(abs(k)),abs(k).max(),np.median(abs(q)),np.percentile(abs(q),90),abs(q).max())+" ".join("%.0f"%x[(v>=l)&(v<l+2)].mean() for l in range(0,15,2)))
show("now",e); show("zero",e-z); show("gain",e-g); show("both",e-z-g)
N=["MV6","MV7","MV8","MV9","LV7","LV8","RS1","REP4","REP5","REP6"]; x=e-z-g; print("both, by run:"," ".join("%s %.0f"%(N[int(j)],x[F[:,0]==j].mean()) for j in np.unique(F[:,0])))
