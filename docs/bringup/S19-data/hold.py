# the 25 nA after a staircase: does it die away over 2 min (capacitor) or stay (zero)? Same voltage reached from below (HL1) and from above (HL2)
import numpy as np,sys
R={}
for n in sys.argv[1:]:
    a=np.genfromtxt(f"D:/pio-build/tmp/tx-0220-{n}.csv",delimiter=","); v=a[:,1]; ch=np.flatnonzero(abs(np.diff(v))>.02)+1; ch=ch[np.r_[True,np.diff(ch)>3]]; e=np.r_[ch,len(a)]
    print(n)
    for p,q in zip(e[:-1],e[1:]):
        s=a[p+11:q-2]; s=s[(s[:,4]==0)&(s[:,1]>.4)]
        if len(s)<10: continue
        if len(s)<400: print("  %6.1f s %6.2f V  %6.1f nA  sd %4.1f"%(a[p,0],s[:,1].mean(),s[:,2].mean(),s[:,2].std()))
        else:
            t=s[:,0]-a[p,0]; o=[]
            for lo,hi in((1,3),(3,6),(6,10),(10,20),(20,30),(30,45),(45,60),(60,80),(80,100),(100,128)):
                h=(t>=lo)&(t<hi); y=s[h,2]; o.append(y.mean()); print("  hold %5.2f V %3d-%3d s %6.1f nA +-%4.1f"%(s[:,1].mean(),lo,hi,y.mean(),y.std()/max(1,len(y))**.5*2))
            R[n]=np.array(o)
if len(R)==2: x,y=R.values(); print("from below less from above:"," ".join("%.1f"%k for k in x-y))
