# leftover after steps per record: raw less model less the stop's end, nA rms; flashed weights without history (as the board ran) | new weights with history
import numpy as np
Wn=((.3,.5),(.5,1.5),(1.5,3),(3,5),(5,8)); T={}
for nm in ('T1','R1','Q1','P1','O3','O2','N1'):
    a=np.genfromtxt(f'D:/pio-build/raw/raw-{nm}.bin.ms.csv',delimiter=',',skip_header=1,usecols=(1,2,4)); r0=[]
    for md in ('tn' if nm=='T1' else 'qn','rnew'):
        m=np.loadtxt(f'{md}/raw-{nm}.bin.model.csv',delimiter=',',usecols=1); n=min(len(a),len(m)); v,g,r=a[:n].T; d=r-m[:n]
        mv=np.where(np.abs(v[10:]-v[:-10])>40)[0]; ed=[i for k,i in enumerate(mv) if k==0 or i-mv[k-1]>50]+[n-300]; o=[]; lv={}
        for s,e in zip(ed[:-1],ed[1:]):
            if e-s<4000 or (g[e-1600:e-100]!=0).any(): continue
            E=d[e-1600:e-100].mean(); lv.setdefault(round(v[e-200]/1000,1),[]).append(E)
            o.append([d[s+int(x*1000):s+int(y*1000)].mean()-E if s+y*1000<e-1000 else np.nan for x,y in Wn])
        o=np.array(o); r0.append(' '.join('%5.0f'%x for x in np.sqrt(np.nanmean(o**2,0)))+' first %+5.0f'%o[0][1]+' level spread %3.0f'%(np.sqrt(np.mean([np.var(x) for x in lv.values() if len(x)>1])) if any(len(x)>1 for x in lv.values()) else np.nan))
        T.setdefault(md if md=='rnew' else 'old',[]).append(o)
    print('%-3s %s  |  %s'%(nm,*r0))
for k,o in T.items(): o=np.vstack(o); print(k,'all',np.round(np.sqrt(np.nanmean(o**2,0))),'stops',len(o))
