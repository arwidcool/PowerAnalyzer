# Are current (IN0) and voltage (IN3) samples mixed or damaged? Raw logs: strict alternation, time grid, zero codes, outliers over 6 sigma, IN0-IN3 correlation.
import re, sys, numpy as np
for f in sys.argv[1:]:
    t=open(f,encoding="utf-8",errors="replace").read().replace(" | ","\n")
    for k,seg in enumerate(t.split("> log 2048")[1:] if "> log 2048" in t else re.split(r"(?m)^=== ",t)[1:]):
        r=[(int(i),int(c),int(x),st) for i,c,x,st in re.findall(r"(?m)^\s*(\d+)\s+[\d.]+ us\s+IN(\d)\s+(\d+)\s+[\d.]+ V\s+(\S+)",seg)]
        r=r[:next((j for j in range(1,len(r)) if r[j][0]<=r[j-1][0]),len(r))]
        if len(r)<1000: continue
        ok=[q for q in r if q[3] not in("drop","blank")]
        alt=sum(1 for a,b in zip(r,r[1:]) if b[0]==a[0]+1 and a[1]==b[1]); oth=[q for q in r if q[1] not in(0,3)]
        o=[]
        for c in (0,3):
            x=np.array([q[2] for q in ok if q[1]==c],float); md=np.median(x); sd=x.std(); o.append(f"IN{c}: mean {x.mean():.1f} rms {sd:.2f} codes, zeros {(x==0).sum()}, >6 sigma {(abs(x-md)>6*sd).sum()}")
        a=np.array([q[2] for q in ok if q[1]==0],float); b=np.array([q[2] for q in ok if q[1]==3],float); n=min(len(a),len(b))
        print(f"{f.split('/')[-1]} #{k}: n {len(r)} same-channel pairs {alt} other ch {len(oth)} drops {len(r)-len(ok)} | {' | '.join(o)} | corr {np.corrcoef(a[:n],b[:n])[0,1]:+.2f}",flush=True)
