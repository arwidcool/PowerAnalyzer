import numpy as np
X=[];Y=[]
for n in ["RZ%d"%k for k in range(1,11)]+["MV6","MV7","MV8","MV9","LV7","LV8","RS1","REP4","REP5","REP6"]:
    a=np.genfromtxt(f"D:/pio-build/tmp/ms-{n}.csv",delimiter=","); t,v,e,c,r=a.T[:5]; e=e/1000; s=np.zeros(len(v)); s[1:-1]=(v[2:]-v[:-2])/2*1000; s4=np.zeros(len(v)); s4[2:-2]=(v[4:]-v[:-4])/4*1000
    k=np.flatnonzero((c>380)&(r==2)&(np.roll(r,1)==2)&(np.roll(r,-1)==2)&(s4<-20)); F=[]
    for g in np.split(k,np.flatnonzero(np.diff(k)>5)+1):
        if len(g)>20: F.append((e[g]-46.1e-3*s4[g]*(61.1-9.87*v[g])).mean())
    # a rise in MID: charge missing over all of its good ms, over the voltage it went
    m=(r==1)&(c>300)&(s>40)&(np.roll(s,1)>40)&(np.roll(s,-1)>40)&(np.roll(r,1)==1)&(np.roll(r,-1)==1); k=np.flatnonzero(m); R=[]
    for g in np.split(k,np.flatnonzero(np.diff(k)>5)+1):
        if len(g)>4: R.append(e[g].sum()/s[g].sum())
    # slow last part of falls, read in MID
    m=(r==1)&(c>380)&(s4<-10)&(s4>-26)&(np.roll(r,1)==1)&(np.roll(r,-1)==1); q=np.flatnonzero(m)
    x=np.mean(F); y=np.median(R) if R else np.nan; X.append(x);Y.append(y)
    print("%-5s falls in HIGH %5.0f uA = C off %+.2f uF | rises in MID, C off %+.3f uF (spread %.3f, n %d) | slow falls in MID %+.1f uA, n %d"%(n,x,x/-117,y,np.std(R) if R else 0,len(R),e[q].mean() if len(q) else np.nan,len(q)))
X,Y=np.array(X),np.array(Y); ok=~np.isnan(Y); print("correlation of the two: RZ runs %.2f, all %.2f"%(np.corrcoef(X[:10][ok[:10]],Y[:10][ok[:10]])[0,1],np.corrcoef(X[ok],Y[ok])[0,1])); print("slope uF/uF",np.polyfit(X[ok]/-117,Y[ok],1))
