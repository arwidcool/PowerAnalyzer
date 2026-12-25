import numpy as np
def dt(y): x=np.linspace(-1,1,len(y)); return y-np.polyval(np.polyfit(x,y,2),x)
R={}
for nm in ('T1','R1','Q1'):
    a=np.loadtxt(f'rnew/raw-{nm}.bin.read.csv',delimiter=','); o=np.loadtxt(f'rold/raw-{nm}.bin.read.csv',delimiter=',')
    v=a[:,1]/1e6; mv=np.r_[0,np.where(np.abs(np.diff(v))>.04)[0]+1,len(v)]
    for s,e in zip(mv[:-1],mv[1:]):
        if e-s<60: continue
        q=slice(e-43,e-3)
        if not a[q,4].all(): continue
        R.setdefault(round(v[q].mean()),[]).append([dt(x).std() for x in (o[q,2],a[q,2],a[q,3])]+[np.abs(dt(a[q,3])).max()])
print('noise of real 0.1 s readings, nA rms:  V  flashed now | 44 uF | new | worst new')
for k in sorted(R): print('%4d  %5.1f %5.1f %5.1f  %4.0f'%(k,*np.sqrt(np.mean(np.array(R[k])**2,0))))
