# App output at rest (0.1 s readings, 3 s after a move on), straight line off: correlation between neighbours and noise against window length
import numpy as np
R=[]
for n in ("RS1","LV8","REP5","REP4","REP6","LV7"):
    try: a=np.genfromtxt(f"D:/pio-build/tmp/tx-new-{n}.csv",delimiter=",")
    except OSError: print(n,"no file"); continue
    mv=np.flatnonzero(abs(np.diff(a[:,1]))>.01)+1; e=np.r_[0,mv,len(a)]; c=0
    for p,q in zip(e[:-1],e[1:]):
        z=a[p+31:q-2]
        if len(z)<20 or z[0,1]<.4 or not np.isfinite(z[:,2]).all() or (z[:,4]!=0).any(): continue
        x=np.arange(len(z)); y=z[:,2]-np.polyval(np.polyfit(x,z[:,2],1),x); s=y.std(); w=len(y)//5*5; m=y[:w].reshape(-1,5).mean(1).std()
        R.append((z[:,1].mean(),s,(y[1:]*y[:-1]).mean()/s**2,(y[2:]*y[:-2]).mean()/s**2,m,abs(y).max()/s,len(y))); c+=1
    print(n,"stops",c)
R=np.array(R); print("V | stops | noise 0.1 s nA | neighbour corr | two apart | noise of 0.5 s means | same if white | if edge error")
for lo,hi in ((0,4),(4,8),(8,11),(11,13),(13,16)):
    g=(R[:,0]>=lo)&(R[:,0]<hi)
    if g.sum()>2: q=np.median(R[g],0); print("%2d-%2d %3d %6.1f %6.2f %6.2f %6.1f %6.1f %6.1f"%(lo,hi,g.sum(),q[1],q[2],q[3],q[4],q[1]/5**.5,q[1]/5))
print("white noise in stops this short gives a neighbour corr of about %.2f"%(-2/np.median(R[:,6])))
g=R[:,0]>11; o=np.argsort(-R[:,1])[:8]; print("noisiest stops: V, nA, neighbour corr, peak/rms:"," ; ".join("%.1f %.0f %.2f %.1f"%(R[i,0],R[i,1],R[i,2],R[i,5]) for i in o))
