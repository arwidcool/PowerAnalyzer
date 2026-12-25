# raw MID samples in the ramp part of a small fall against the tail at the same current: spread, clipping, spectrum
import numpy as np
Q=512; dt=Q*1.25e-6; acc={"ramp early":[], "ramp full":[], "tail":[], "rest low":[]}; info={k:[] for k in acc}
for n in ("REP4","LV8"):
    b=np.fromfile(f"D:/pio-build/raw/raw-{n}-1222.bin",np.uint8); k=len(b)//6232; b=b[:k*6232].reshape(k,6232)
    F=b[:,4184:].reshape(-1); c=b[:,88:4184].copy().view("<u2").reshape(-1); f=F.reshape(-1,Q); cc=c.reshape(-1,Q); ch=f&7; st=f>>4&3
    v3=(ch==3)&(st==0); V=np.where(v3,cc,0).sum(1)/np.maximum(v3.sum(1),1)*2.5/65536/.153976
    I=np.zeros(len(V)); I[2:-2]=46.1*(1+.018/46.1*(V[2:-2]-7))*(V[4:]-V[:-4])/4/dt; g=np.zeros(len(V)); g[2:-2]=I[4:]-I[:-4]
    m=((ch==1)&(st==0)).sum(1)
    full=(m>250)&(np.roll(m,1)>250)&(np.roll(m,-1)>250)&(V>8)
    for key,q in (("ramp early",full&(abs(I+720)<60)&(g<-60)),("ramp full",full&(abs(I+1000)<60)&(abs(g)<30)),("tail",full&(abs(I+720)<60)&(g>60))):
        for j in np.flatnonzero(q)[:400]:
            s=cc[j][(ch[j]==1)&(st[j]==0)].astype(float); acc[key].append(s[:250]); info[key].append((I[j],V[j]))
for k in("ramp early","ramp full","tail"):
    s=np.array(acc[k]); 
    if len(s)<3: print(k,"few",len(s)); continue
    d=s-s.mean(1,keepdims=True); sp=(abs(np.fft.rfft(d*np.hanning(250),axis=1))**2).mean(0)**.5/ (250*.5)*2; fr=np.fft.rfftfreq(250,1/4e5)/1e3; top=np.argsort(-sp)[:6]
    print("%-11s n %3d I %.0f V %.1f mean %.0f sd %.1f codes min %d p0.1 %.0f p1 %.0f p99 %.0f max %d skew %.2f"%(k,len(s),*np.mean(info[k],0),s.mean(),d.std(),s.min(),np.percentile(s,.1),np.percentile(s,1),np.percentile(s,99),s.max(),(d**3).mean()/d.std()**3),"| kHz:"," ".join("%.0f=%.1f"%(fr[t],sp[t]) for t in sorted(top)))
    h=np.histogram(s,bins=[0,1,5,10,20,40,80,120,160,200,300,400,500,600,800,1000,2000])[0]; print("   share % by code",[ "%.2f"%(x*100/s.size) for x in h])
