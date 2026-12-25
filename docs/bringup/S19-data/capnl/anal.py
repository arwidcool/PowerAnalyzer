import numpy as np,sys
from collections import defaultdict
R=defaultdict(dict);info={}
for l in open('res.csv'):
    r,s,w,e,v,rf,t0=l.strip().split(',');R[r,int(s)][int(w)]=float(e);info[r,int(s)]=(float(v),int(t0))
for rec in sys.argv[1:]:
    V=np.genfromtxt(f'D:/pio-build/raw/raw-{rec}.bin.ms.csv',delimiter=',',skip_header=1);v=V[:,1]/1000;rg=V[:,2];raw=V[:,4]
    print(rec,'stop  Vland | dwells before: V(ms) ... | off-LOW ms before | err 15-30 30-60 60-100 100-200 200-400')
    for (r,s),(vl,t0) in sorted(info.items()):
        if r!=rec: continue
        # dwell list going back 4 s
        seq=[];k=t0-1
        while k>0 and k>t0-6000 and len(seq)<5:
            j=k
            while j>0 and abs(v[j-1]-v[k])<0.01: j-=1
            if k-j>=60: seq.append('%.2f(%d)'%(v[k],k-j))
            k=j-1
        off=int(np.sum(rg[max(0,t0-300):t0]!=0))
        print(s,'%.2f'%vl,'<-',' '.join(seq[1:] if seq and abs(float(seq[0].split('(')[0])-vl)<.05 else seq),'|',off,'|',' '.join('%6.0f'%R[r,s].get(w,np.nan) for w in (2,3,4,5,6)))
