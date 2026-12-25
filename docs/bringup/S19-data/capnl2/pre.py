# voltage history before each raw record, from the page's reading log, aligned on the record's own steps: pre-NAME.csv = OUT+ in V every 0.1 s, oldest first
import numpy as np,os,time
T=[];V=[]
with open('D:/pio-build/tmp/spool/readings.log',errors='replace') as h:
    for l in h:
        p=l.split()
        if len(p)==3 and p[1]!='E':
            try: T.append(float(p[0]));V.append(float(p[1]))
            except ValueError: pass
T=np.array(T);V=np.array(V)
for nm in '2,3,4,8,9,10,11,12,casesA,casesB,casesR,spike1,V1,X1,Y1,Z1,N1,O2,O3,P1,Q1,R1,T1'.split(','):
    c=[f'{d}/raw-{nm}.bin' for d in ('D:/pio-build/raw','D:/pio-build/capnl/log')]; c=[x for x in c if os.path.exists(x+'.ms.csv')]
    if not c: print(nm,'no record'); continue
    a=np.genfromtxt(c[0]+'.ms.csv',delimiter=',',skip_header=1,usecols=1)/1000.; n=len(a)
    src=[x for x in (c[0],c[0]+'.ev') if os.path.exists(x)]
    if not src: print(nm,'no time'); continue
    best=(9,0)
    for t1 in {os.path.getmtime(x) for x in src}:
        t0=t1-n/1000.-1.5
        for off in np.arange(-6,6.01,.1):
            tt=np.arange(5,n/1000.-3,.5); k=np.searchsorted(T,t0+off+tt); k=np.minimum(k,len(T)-1)
            ok=np.abs(T[k]-t0-off-tt)<.4
            if ok.sum()<.6*len(tt): continue
            e=np.median(np.abs(V[k][ok]-a[(tt[ok]*1000).astype(int)]))+np.mean(np.minimum(1,np.abs(V[k][ok]-a[(tt[ok]*1000).astype(int)])))
            if e<best[0]: best=(e,t0+off)
    if best[0]>.35: print(nm,time.strftime('%d %H:%M',time.localtime(max(os.path.getmtime(x) for x in src))),'no history in the log (misfit %.2f)'%best[0]); continue
    t0=best[1]; g=np.arange(-1800,0,.1); k=np.searchsorted(T,t0+g,side='right')-1; k=np.maximum(k,0)
    gap=(t0+g-T[k]); p=np.where(gap<60,V[k],np.nan)
    # inside a gap over 60 s: the last value known
    p=np.where(np.isfinite(p),p,V[k]); p[-3:]=a[0] if np.isfinite(a[0]) else p[-3:]
    np.savetxt(f'D:/pio-build/capnl2/pre-{nm}.csv',p,fmt='%.4f')
    print(nm,time.strftime('%d %H:%M:%S',time.localtime(t0)),'misfit %.3f'%best[0],'worst gap %.0f s'%gap.max(),'max in last 1/5/30 min %.1f %.1f %.1f'%(p[-600:].max(),p[-3000:].max(),p.max()),'share above 1 V %.2f'%(p>1).mean())
