# zjit.py zscen-N.txt ...: per closed dwell, mean and rms of the 0.1 s readings from 3 to 15 s, and p-p
import sys,statistics as S
for fn in sys.argv[1:]:
    d={}; k=0; last=None
    for l in open(fn):
        p=l.split()
        if p[0]!="closed" or len(p)!=5: continue
        t=float(p[2]); key=(p[1])
        if last is None or t<last: k+=1
        last=t; d.setdefault((k,key),[]).append((t,float(p[4])))
    out=[]
    for (k,v),r in d.items():
        x=[i for t,i in r if t>=3]
        out.append(f"{v}V mean {S.mean(x):+6.1f} rms {S.pstdev(x):5.1f} pp {max(x)-min(x):5.0f}")
    print(fn+": "+" | ".join(out))
