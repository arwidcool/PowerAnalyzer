# each sweep in the records: what the 8 stops read (with the line in use before it), and how far the level moved
import numpy as np,glob,os,re
V=(1,5,9,13,11,7,3,.5)
for f in sorted(glob.glob("D:/pio-build/tmp/tx-0220-*.csv"),key=os.path.getmtime):
    a=np.genfromtxt(f,delimiter=",")
    if len(a)<350: continue
    v=a[:,1]; o=[]; k=0; i=0
    ch=np.flatnonzero(abs(np.diff(v))>.02)+1; ch=ch[np.r_[True,np.diff(ch)>3]] if len(ch) else ch; e=np.r_[ch,len(a)]
    for p,q in zip(e[:-1],e[1:]):
        if a[p,0]>34 or k>7: break
        s=a[p+11:q-1]
        if 15<len(s)<30 and abs(s[:,1].mean()-V[k])<.12: o.append((s[:,2].mean(),s[:,2].std()/len(s)**.5*2)); k+=1
    if k==8:
        y=np.array(o)[:,0]; d=np.array([-11,7,0,11,-22,-7,-4,3]); z=y-d; print("%-5s"%re.findall("0220-(.*).csv",f)[0]," ".join("%6.1f"%x for x in y)," level shift %6.1f  scatter round its own line %5.1f"%(np.median(z),np.std(z-np.polyval(np.polyfit(V,z,1),V))),flush=True)
