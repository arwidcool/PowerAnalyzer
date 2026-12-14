# Low-range noise vs averaged output rate from avgnoise.txt (F28 28.37). Boxcar blocks of the 400 kSPS IN0 stream.
import re, sys, numpy as np
t=open(sys.argv[1],encoding="utf-8",errors="replace").read()
logs=[]
for seg in t.split("> log 2048")[1:]:
    v=[float(x) for ch,x in re.findall(r"IN(\d) +-?\d+ +[\d.]+ V +(-?[\d.]+) uA",seg) if ch=="0"]
    if len(v)>=1000: logs.append(np.array(v[:1024]))
print("logs", len(logs), flush=True)
spec400=0.111
for N,rate in ((1,"400 k"),(4,"100 k"),(8,"50 k"),(40,"10 k"),(100,"4 k"),(400,"1 k"),(1024,"390")):
    m=[]
    for x in logs:
        nb=len(x)//N
        if nb<2 and N<1024: continue
        m.append(x[:nb*N].reshape(nb,N).mean(1) if N<1024 else np.array([x.mean()]))
    allm=np.concatenate(m)
    # rms per block within a log (removes slow drift between logs) unless one block per log
    if N<1024: r=np.sqrt(sum(((b-b.mean())**2).sum() for b in m)/sum(len(b)-1 for b in m))
    else: r=allm.std(ddof=1)
    sp=spec400*np.sqrt(400e3/N/400e3)*1e3
    print(f"{rate:>6} SPS  N={N:4d}  measured {r*1e3:8.1f} nA rms   spec-scaled {sp:6.1f} nA   blocks {len(allm)}", flush=True)
w=[(float(a),float(b)) for a,b in re.findall(r"window ([\d.]+) s:.*?IN0 INA_IN_HIGH.*?I mean (-?[\d.]+) uA",t)]
w=w[1:]
if w:
    d=np.array([b for a,b in w]); ws=np.array([a for a,b in w])
    print(f"stats windows n {len(d)}, window {ws.mean()*1e3:.0f} ms (= {1/ws.mean():.1f} SPS): rms of means {d.std(ddof=1)*1e3:.1f} nA", flush=True)
