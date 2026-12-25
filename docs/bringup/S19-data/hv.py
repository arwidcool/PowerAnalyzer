# raw samples round every change into HIGH (flags bits 2:0 = 2): python hv.py NAME...
import numpy as np,sys
for nm in sys.argv[1:]:
    p=f"D:/pio-build/raw/raw-{nm}-1223.bin"
    m=np.memmap(p,np.uint8,"r"); n=len(m)//6232
    m=m[:n*6232].reshape(n,6232)
    hits=[]
    for a in range(0,n,20000):
        f=np.asarray(m[a:a+20000,4184:6232]); h=((f&7)==2).any(1)
        hits+=list(np.nonzero(h)[0]+a)
    print(nm,n,"frames, with HIGH:",len(hits),flush=True)
    runs=[]
    for h in hits:
        if runs and h-runs[-1][1]<40: runs[-1][1]=h
        else: runs.append([h,h])
    for r in runs[:12]:
        a=max(r[0]-1,0); b=min(r[0]+2,n)
        c=np.asarray(m[a:b,88:4184]).copy().reshape(-1).view("<u2"); f=np.asarray(m[a:b,4184:6232]).reshape(-1)
        i0=np.nonzero((f&7)==2)[0][0]
        print(f"  t {r[0]*2048/8e5:.3f} s, {r[1]-r[0]+1} frames; samples before (ch, state, uV / mA):")
        out=[]
        for k in range(max(i0-56,0),i0+14):
            ch=f[k]&7; st=(f[k]>>4)&3; uv=c[k]*2.5e6/65536
            if ch==3: out.append(f"V{uv*1e-6/0.153976:.4f}")
            elif ch<3: out.append(f"{'LMH'[ch]}{'_db?'[st]}{c[k]}")
        print("   "," ".join(out),flush=True)
