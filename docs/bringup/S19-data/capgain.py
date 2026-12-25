# one factor on the firmware's capacitor model, per raw record: leftover (raw - k*model) after each step less the same dwell's end
import numpy as np,glob,os,re,sys
W=((300,500),(500,1500),(1500,3000),(3000,5000),(5000,8000))
T={}
for f in sorted(glob.glob('raw-*.bin.model.csv')):
    nm=f[4:-14]; ms=None
    for d in ('D:/pio-build/raw','D:/pio-build/capnl/log','.'):
        p=f'{d}/raw-{nm}.bin.ms.csv'
        if os.path.exists(p): ms=p;break
    if not ms: continue
    a=np.genfromtxt(ms,delimiter=',',skip_header=1,usecols=(1,2,4)); m=np.loadtxt(f,delimiter=',',usecols=1)
    n=min(len(a),len(m)); v=a[:n,0]; g=a[:n,1]; r=a[:n,2]; m=m[:n]
    ok=np.isfinite(r)&np.isfinite(v)&(g==0)
    mv=np.where(np.abs(v[10:]-v[:-10])>40)[0]; st=[]
    for i in mv:
        if not st or i-st[-1][1]>50: st.append([i,i])
        else: st[-1][1]=i
    rows=[]
    for k,(s,e) in enumerate(st):
        nx=st[k+1][0] if k+1<len(st) else n-600
        if nx-e<6000 or not 400<v[min(nx-50,n-1)]: continue
        if 3150<v[nx-50]<3650: continue
        q=np.arange(nx-1500,nx-30); q=q[ok[q]]
        if len(q)<700: continue
        for j,(lo,hi) in enumerate(W):
            if e+hi>nx-1500: continue
            p=np.arange(e+lo,e+hi); p=p[ok[p]]
            if len(p)<.8*(hi-lo): continue
            rows.append((j,r[p].mean()-r[q].mean(),m[p].mean()-m[q].mean(),e/1000,v[nx-50]))
    if len(rows)<4: continue
    T[nm]=np.array(rows)
def k(x):
    w=1/np.maximum(np.abs(x[:,2]),200); return (x[:,1]*x[:,2]*w*w).sum()/(x[:,2]**2*w*w).sum()
print('record  figures  best factor   per window 0.3-0.5 0.5-1.5 1.5-3 3-5 5-8 | leftover rms at factor 1 -> own best')
for nm,x in T.items():
    K=k(x); pw=[('%.3f'%k(x[x[:,0]==j]) if (x[:,0]==j).sum()>1 else '  -  ') for j in range(5)]
    R=lambda q:' '.join('%4.0f'%np.sqrt(((y[:,1]-q*y[:,2])**2).mean()) if len(y:=x[x[:,0]==j]) else '   -' for j in range(5))
    print('%-7s %4d   %.3f   %s | %s -> %s'%(nm,len(x),K,' '.join(pw),R(1),R(K)))
