# where no value: per run of current samples that MID cannot give (at its lower end) or that LOW cannot give, in falls
import numpy as np,sys
n=sys.argv[1]; b=np.memmap(f"D:/pio-build/raw/raw-{n}.bin",np.uint8,"r"); k=len(b)//6232; b=b[:k*6232].reshape(k,6232); mv=((b[:,4184:]>>4&3)==1).any(1); mv=np.convolve(mv,np.ones(21),"same")>0; b=b[mv]; F=b[:,4184:].reshape(-1); c=b[:,88:4184].copy().view("<u2").reshape(-1); ch=F&7; ok=(F>>4&3)==0
for r,nm in((0,"LOW"),(1,"MID")):
    e=ok&(ch==r)&(c<107); i=np.flatnonzero(e); print(nm,"at its lower end:",len(i),"samples, %.1f ms"%(len(i)/400))
    if len(i)>1:
        s=np.flatnonzero(np.r_[True,np.diff(i)>4000]); q=np.r_[s,len(i)]
        for a,z in zip(q[:-1],q[1:]):
            if z-a>200:
                w=c[max(0,i[a]-4000):i[a]]; vv=w[(ch[max(0,i[a]-4000):i[a]]==3)]; print("   %5d samples over %.1f ms at %.2f V"%(z-a,(i[z-1]-i[a])/800,vv.mean()*38.147e-6/.153976 if len(vv) else -1))
