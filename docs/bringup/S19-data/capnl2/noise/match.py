# 0.1 s readings, spacing 100 ms, charge-preserving: box(100 ms) * box(2h) on current AND on dV/dt. now = firmware (V behind an 8 ms low-pass, current not)
import numpy as np
def dt(y,o=2): x=np.linspace(-1,1,len(y)); return y-np.polyval(np.polyfit(x,y,o),x)
def ma(x,w): c=np.r_[0,np.cumsum(x)]; return (c[w:]-c[:-w])/w
rows={}
for nm,md in (('T1','tn'),('R1','qn'),('Q1','qn')):
    a=np.genfromtxt(f'D:/pio-build/raw/raw-{nm}.bin.ms.csv',delimiter=',',skip_header=1,usecols=(1,2,4)); m=np.loadtxt(f'D:/pio-build/creepfw/{md}/raw-{nm}.bin.model.csv',delimiter=',',usecols=1)
    n=min(len(a),len(m)); v,g,r=a[:n].T; m=m[:n]
    mv=np.where(np.abs(v[10:]-v[:-10])>40)[0]; ed=[i for k,i in enumerate(mv) if k==0 or i-mv[k-1]>50]+[n-300]
    for s,e in zip(ed[:-1],ed[1:]):
        if e-s<6000: continue
        q=slice(e-4100,e-100)
        if (g[q]!=0).any(): continue
        R,V=r[q],(v[q]-v[q].mean())*1000; W=100; o=[]
        b=lambda y:y[:len(y)//W*W].reshape(-1,W).mean(1)
        o+=[dt(b(R)).std(),dt(b(R-m[q])).std()]
        for tau in (8,):   # same 8 ms low-pass on both
            k=1/tau; lr=np.zeros(4000); lv=np.zeros(4000); x=R[0]; y=V[:20].mean()
            for i in range(4000): x+=k*(R[i]-x); y+=k*(V[i]-y); lr[i]=x; lv[i]=y
            z=lr[1:]-44*np.diff(lv); o.append(dt(b(z[100:])).std())
        for h2 in (10,20,30,50,100):
            z=ma(R,h2)[1:]-44*np.diff(ma(V,h2)); o.append(dt(b(z)).std())
        for W2 in (300,500):
            z=ma(R,100)[1:]-44*np.diff(ma(V,100)); zz=z[:len(z)//W2*W2].reshape(-1,W2).mean(1); o.append(dt(zz,1).std())
        rows.setdefault(round(v[q].mean()/1000),[]).append(o)
print('   V   raw  now | both 8ms LP | both box 10  20  30  50 100 ms | 0.3 s, 0.5 s reading (box 100)')
for V0 in sorted(rows): print('%4d '%V0+' '.join('%5.1f'%x for x in np.sqrt(np.mean(np.array(rows[V0])**2,0))))
