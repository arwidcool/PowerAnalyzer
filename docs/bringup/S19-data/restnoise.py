# Noise of 0.1 s readings at rest, nA rms, straight line off: raw LOW current alone, less C dV/dt with OUT+ taken over
# different edge lengths, and the app's own output. Raw samples; no reading is changed. Rest = 3 s after a move on.
import numpy as np, os
F=39; C=47e-6; ALL=[]
def det(y):
    x=np.arange(len(y)); return y-np.polyval(np.polyfit(x,y,1),x)
for n in ("RS1","RZ1","RZ4","RZ7","RZ11","RZ12","LV8","REP5"):
    p=f"D:/pio-build/raw/raw-{n}-1222.bin"
    if not os.path.exists(p): print(n,"no record"); continue
    m=np.memmap(p,np.uint8,"r"); k=len(m)//6232; I=np.full(k,np.nan); V=np.full(k,np.nan)
    for a in range(0,k,4000):
        b=np.array(m[a*6232:min(k,a+4000)*6232]).reshape(-1,6232); c=b[:,88:4184].copy().view("<u2").astype(np.float64); f=b[:,4184:]; ch=f&7; ok=(f>>4&3)==0
        q=(ch==0)&ok; s=q.sum(1); I[a:a+len(b)]=np.where(s>900,np.where(q,c,0).sum(1)/np.maximum(s,1),np.nan)*9.5367
        q=(ch==3)&ok; s=q.sum(1); V[a:a+len(b)]=np.where(s>900,np.where(q,c,0).sum(1)/np.maximum(s,1),np.nan)*38.147e-6/.153976
    t=np.genfromtxt(f"D:/pio-build/tmp/tx-new-{n}.csv",delimiter=",") if os.path.exists(f"D:/pio-build/tmp/tx-new-{n}.csv") else None
    mv=np.flatnonzero(~(abs(V[4:]-V[:-4])<.01))+4; e=np.r_[0,mv,k]; R=[]
    for a,b in zip(e[:-1],e[1:]):
        a0=a+1172; w=(b-8-a0)//F
        if w<15 or not V[a0]>.4: continue
        i=I[a0:a0+w*F].reshape(w,F).mean(1); r=[np.mean(V[a0:b-8]),det(i).std()]
        dt=F*2.56e-3
        for g in (2,8,20):   # frames averaged on each side of a window's edge
            ed=np.array([V[a0+j*F-g//2:a0+j*F+g-g//2].mean() for j in range(w+1)]); d=C*np.diff(ed)/dt*1e9; r+=[det(i-d).std()]
            if g==8: x=det(d); y=det(i); r+=[(x@y)/(x@x)]
        if t is not None:
            z=t[(t[:,0]>a0*2.56e-3+.1)&(t[:,0]<(b-8)*2.56e-3-.1),2]; r+=[det(z).std() if len(z)>10 and np.isfinite(z).all() else np.nan]
        else: r+=[np.nan]
        R.append(r)
    if not R: print(n,"no long stops"); continue
    R=np.array(R); ALL.append(R); q=np.nanmedian(R,0); w=np.nanmax(R,0)
    print("%-5s stops %3d | median: raw %5.1f  edges 5 ms %5.1f  20 ms %5.1f  51 ms %5.1f  app %5.1f | worst: %5.1f %5.1f %5.1f %5.1f %5.1f | share of C dV/dt seen in current %.2f"%(n,len(R),q[1],q[2],q[3],q[5],q[6],w[1],w[2],w[3],w[5],w[6],q[4]),flush=True)
A=np.concatenate(ALL); print("by voltage, median: V | raw | 5 ms | 20 ms | 51 ms | app | share")
for v in range(0,16,2):
    g=(A[:,0]>=v)&(A[:,0]<v+2)
    if g.sum()>2: q=np.nanmedian(A[g],0); print("%2d-%2d (%2d) %6.1f %6.1f %6.1f %6.1f %6.1f %6.2f"%(v,v+2,g.sum(),q[1],q[2],q[3],q[5],q[6],q[4]))
