# Band split of the LOW current noise in a log 2048 (IN0, 400 kSPS) and of OUT+ (IN3). Short records, so a light FFT.
import re, sys, numpy as np
for f in sys.argv[1:]:
    t=open(f,encoding="utf-8",errors="replace").read()
    for k,seg in enumerate(t.split("> log 2048")[1:]):
        seg=seg.split("\n")[0] if "|" in seg.split("\n")[0] and len(seg.split("\n")[0])>5000 else seg
        x=np.array([float(a) for a in re.findall(r"IN0 +-?\d+ +[\d.]+ V +(-?[\d.]+) uA",seg)][:1024])
        if len(x)<1000: print(f,k,"short",len(x)); continue
        n=len(x); X=np.fft.rfft(x-x.mean()); P=2*abs(X)**2/n**2; fr=np.fft.rfftfreq(n,2.5e-6)
        b=[(0,2e3),(2e3,1e4),(1e4,5e4),(5e4,2.01e5)]
        print(f"{f.split('/')[-1]} #{k} mean {x.mean():.1f} uA rms {x.std():.3f} uA | "+"  ".join(f"{lo/1e3:g}-{hi/1e3:g}k {np.sqrt(P[(fr>lo)&(fr<=hi)].sum()):.2f}" for lo,hi in b)+" | peaks "+", ".join(f"{fr[i]/1e3:.1f}k {np.sqrt(P[i]):.2f}" for i in np.argsort(P)[-5:][::-1]),flush=True)
