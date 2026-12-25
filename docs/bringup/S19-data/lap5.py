# position in the ring and distance since the last pause for every slot whose one-round-old slot holds a voltage code
import numpy as np,struct
V={"FS8":[16.568,161.416,181.002,199.393],"FL8":[165.061],"FS3":[60.068],"FS6":[179.538]}
m=np.memmap("D:/pio-build/raw/raw-FS8-1223.bin",np.uint8,"r")
for k in range(3): print("hdr",struct.unpack("<22I",bytes(m[k*6232:k*6232+88])))
for nm,ts in V.items():
    m=np.memmap(f"D:/pio-build/raw/raw-{nm}-1223.bin",np.uint8,"r"); n=len(m)//6232; m=m[:n*6232].reshape(n,6232)
    for t in ts:
        k=int(round(t*8e5/2048)); a=max(k-24,0); b=k+3
        c=np.asarray(m[a:b,88:4184]).copy().reshape(-1).view("<u2").astype(int); f=np.asarray(m[a:b,4184:6232]).reshape(-1)
        i=np.arange(len(c)); h=i[(f&7)==2]; hh=h[h>=(k-a-1)*2048][0]
        g=i[(i<hh)&((f&7)==1)&((f>>4&3)==0)][-1]
        dr=i[(f>>4&3)==1]; d2=dr[dr<=g+2]
        cand=i[16384:g+3]; cand=cand[((f[cand]&1)==1)&((f[cand]&7)==1)&(c[cand-16384]>41500)&((f[cand-16384]&7)==1)]
        print(nm,t,"trip slot in record",a*2048+g+2,"mod 16384:",(a*2048+g+2)%16384,"since last drop",int(g+2-d2[-1]),"pauses before (gaps)",np.diff(d2[-12:]).tolist(),"| earlier stale highs that did not trip, slots before:",(g+2-cand)[-12:].tolist(),flush=True)
