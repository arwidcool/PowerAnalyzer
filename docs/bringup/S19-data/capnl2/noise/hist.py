import numpy as np,os,time
f='D:/pio-build/tmp/spool/readings.log'; T=[];V=[]
with open(f,errors='replace') as h:
    for l in h:
        p=l.split()
        if len(p)==3 and p[1]!='E':
            try: T.append(float(p[0]));V.append(float(p[1]))
            except ValueError: pass
T=np.array(T);V=np.array(V); print('log',time.strftime('%d %H:%M',time.localtime(T[0])),'to',time.strftime('%d %H:%M:%S',time.localtime(T[-1])),len(T))
for nm in ('N1','O2','O3','P1','Q1','R1','T1'):
    p=f'D:/pio-build/raw/raw-{nm}.bin.ev'; b=f'D:/pio-build/raw/raw-{nm}.bin'
    last=open(p).read().split('\n'); last=[l for l in last if l][-1]; end=os.path.getmtime(p); t0=end-float(last.split()[0])
    o=[]
    for back in (30,60,300,1200,3600):
        k=(T>t0-back)&(T<t0); o.append('%5.1f(%d)'%(V[k].max(),k.sum()) if k.any() else '   - ')
    hi=np.where((T<t0)&(V>1))[0]; hs=[]
    if len(hi):
        k=(T<t0)&(T>t0-1500); tt,vv=T[k],V[k]; i=0
        ch=np.where(np.abs(np.diff(vv))>.3)[0]; pv=None
        for c in ch:
            if c+6<len(vv) and abs(vv[c+6]-(pv if pv is not None else -9))>.4: pv=vv[c+6]; hs.append('%.0f:%.1f'%(tt[c]-t0,pv))
    print(nm,time.strftime('%d %H:%M:%S',time.localtime(t0)),'max before, 30 s 1 min 5 20 60:',' '.join(o),'| last over 1 V: %s s ago'%('%.0f'%(t0-T[hi[-1]]) if len(hi) else '?'),'\n    ',' '.join(hs[-26:]))
