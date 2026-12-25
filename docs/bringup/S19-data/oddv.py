# single samples far from both neighbours of the same channel, marked valid: oddv.py <raw.bin>...
import numpy as np,sys,os
for R in sys.argv[1:]:
    b=np.memmap(R,np.uint8,"r"); k=len(b)//6232; b=b[:k*6232].reshape(k,6232); tot=0; hits=[]
    for a in range(0,k,4000):
        q=b[a:a+4000]; F=np.array(q[:,4184:]); c=np.array(q[:,88:4184]).view("<u2").astype(np.int32); lost=np.array(q[:,28:32]).view("<u4").ravel()
        f=F.ravel(); cc=c.ravel(); v=np.flatnonzero(((f&7)==3)&((f>>4&3)==0)); x=cc[v]; tot+=len(v)
        d1=x[1:-1]-x[:-2]; d2=x[1:-1]-x[2:]; e=np.flatnonzero((abs(d1)>300)&(abs(d2)>300)&(np.sign(d1)==np.sign(d2))&(abs(x[2:]-x[:-2])<200))
        for i in e: s=v[i+1]; hits.append((a+s//2048,s%2048,x[i],x[i+1],x[i+2],int(lost[s//2048])))
    print(os.path.basename(R),"valid voltage samples",tot,"odd",len(hits),flush=True)
    for h in hits[:12]: print("   frame %d sample %d codes %d [%d] %d lost %d"%h,flush=True)
