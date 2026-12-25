# what is missing from MID during the ramp of a small fall: flags per block, and the raw samples folded at the 100 us DAC tick
import numpy as np
Q=512; dt=Q*1.25e-6
b=np.fromfile("D:/pio-build/raw/raw-LV8-1222.bin",np.uint8); k=len(b)//6232; b=b[:k*6232].reshape(k,6232)
F=b[:,4184:].reshape(-1); c=b[:,88:4184].copy().view("<u2").reshape(-1); f=F.reshape(-1,Q); cc=c.reshape(-1,Q); ch=f&7; st=f>>4&3
v3=(ch==3)&(st==0); V=np.where(v3,cc,0).sum(1)/np.maximum(v3.sum(1),1)*2.5/65536/.153976
I=np.zeros(len(V)); I[2:-2]=46.1*(1+.018/46.1*(V[2:-2]-7))*(V[4:]-V[:-4])/4/dt; g=np.zeros(len(V)); g[2:-2]=I[4:]-I[:-4]
mid=((ch==1)).sum(1)>200
for nm,q in (("ramp early",mid&(V>8)&(abs(I+720)<80)&(g<-60)),("ramp full",mid&(V>8)&(abs(I+1000)<60)&(abs(g)<30)),("tail",mid&(V>8)&(abs(I+720)<80)&(g>60))):
    j=np.flatnonzero(q); print(nm,len(j),"blocks | per block: channel counts",[ "%.1f"%((ch[j]==x).sum()/max(len(j),1)) for x in range(5)],"| state in MID",["%.1f"%(((ch[j]==1)&(st[j]==x)).sum()/max(len(j),1)) for x in range(4)],"other flag bits",["%.1f"%(((f[j]>>x)&1).sum()/max(len(j),1)) for x in(3,6,7)])
    if len(j)==0: continue
    # position of dropped samples and codes around them
    i=(j[:,None]*Q+np.arange(Q)).ravel(); i=i[(i>400)&(i<len(F)-400)]
    m=(F[i]&7)==1; dr=i[m&((F[i]>>4&3)!=0)]; ok=i[m&((F[i]>>4&3)==0)]
    if len(dr):
        first=dr[np.r_[True,np.diff(dr)>3]]; gaps=np.diff(first); gaps=gaps[gaps<1000]; print("   dropped runs",len(first),"mean length %.1f samples, every %.0f slots = %.1f us (median)"%(len(dr)/len(first),np.median(gaps) if len(gaps) else 0,np.median(gaps)*1.25 if len(gaps) else 0),"dropped mean code %.0f, kept %.0f"%(c[dr].mean(),c[ok].mean()))
        o=[]
        for a in range(-20,90,5):
            t=(first[:,None]+np.arange(a,a+5)); t=t[t[:,0]>0]; z=(F[t]&7)==1; o.append("%d:%.0f/%.0f"%(a*1.25,c[t][z].mean() if z.any() else 0,100*((F[t]>>4&3)[z]!=0).mean() if z.any() else 0))
        print("   us after a drop : mean code / % dropped ->"," ".join(o))
