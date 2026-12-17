# noise of a rawcap.py file: against averaging time, by frequency, and how much of it follows OUT+
import sys,numpy as np
z=np.load(sys.argv[1]); c,f,ix,ev=z["c"],z["f"],z["i"],z["ev"]; FS=4e5; L=2.5/65536
def seg(a,b):
    m=(ix>=a)&(ix<b); out=[]
    for ch,g,o in((0,1e6/4000,.05008),(3,1/.153976,0)):
        k=m&((f&7)==ch)&((f&0x30)==0); n=((ix[k]-a)//2).astype(int); x=np.interp(np.arange((b-a)//2),n,(c[k]*L-o)*g); out.append(x)
    return out
E=[int(e[0]) for e in ev]+[int(ix[-1])]
for j,s in((0,2.),(3,4.)):
    I,V=seg(E[j+1]-int(s*8e5),E[j+1]); T=np.arange(len(I))/FS; I=I-np.polyval(np.polyfit(T,I,2),T); V0=V.mean(); V=V-np.polyval(np.polyfit(T,V,2),T)
    print(f"{ev[j][1]:g} V: rms {I.std():.3f} uA at 400 kSPS, OUT+ reading rms {V.std()*1e3:.2f} mV")
    for w in(1,2,5,10,16.6667,20,33.3333,50,100,200):
        n=int(w*FS/1e3); k=len(I)//n; print(f"   mean over {w:5.1f} ms: {I[:k*n].reshape(k,n).mean(1).std():.3f} uA",end="")
    print(); N=1<<17; W=np.hanning(N); P=np.mean([np.abs(np.fft.rfft(I[a:a+N]*W))**2 for a in range(0,len(I)-N,N//2)],0)/(W**2).sum()/FS*2; fr=np.fft.rfftfreq(N,1/FS); d=fr[1]
    print("   bands uA rms:",", ".join(f"{a}-{b} Hz {np.sqrt(P[(fr>=a)&(fr<b)].sum()*d):.3f}" for a,b in((3,20),(20,45),(45,55),(55,65),(65,200),(200,700),(700,1500),(1500,5000),(5000,2e4),(2e4,2e5))))
    top=np.argsort(P)[::-1]; pk=[]
    for t in top:
        if all(abs(fr[t]-q)>15 for q in pk) and fr[t]>6: pk.append(fr[t])
        if len(pk)==8: break
    print("   peaks Hz:",", ".join(f"{q:.0f} ({np.sqrt(P[(fr>q-8)&(fr<q+8)].sum()*d):.3f})" for q in pk))
