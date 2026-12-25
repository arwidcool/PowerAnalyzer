# swb.py zl.txt SUFFIX NAMES : deviation of each sweep stop (relay open) from the line of the later closed stops, board replay
import sys,re,subprocess,numpy as np
exec(open("D:/pio-build/tmp/learn.py").read().split("def line")[1].join(["def line",""]).split("f=lambda")[0])
J="D:/pio-build/jfit/";EXE=J+(sys.argv[2] if sys.argv[2]!="-" else "fwread.exe");ALL=[]
for n in sys.argv[3:]:
    m="D:/pio-build/raw/raw-%s.bin"%n; o=J+"sw-%s.csv"%n
    subprocess.run([EXE,"D:/pio-build/capnl2/pre-%s.csv"%n,m+".ms.csv",sys.argv[1],"24357","128",o],creationflags=0x08000000,timeout=120,check=True)
    d=np.genfromtxt(o,delimiter=","); on=[float(l.split()[0]) for l in open(m+".ev") if "OUTP ON" in l or "k1 1" in l]; ton=33.5
    S=[]
    for s in np.unique(d[:,3]):
        k=d[(d[:,3]==s)&np.isfinite(d[:,4])]; a=k[k[:,2]>=1]
        if len(a)>=15: S.append((k[0,0],a[:,1].mean(),a[:,4].mean(),a[a[:,2]>=3][:,4].mean() if (a[:,2]>=3).sum()>9 else np.nan))
    S=np.array(S); la=S[(S[:,0]>ton+3)&np.isfinite(S[:,3])]; c=line(la[:,1],la[:,3]); sw=S[S[:,0]<ton]; sw=sw[sw[:,1]>.3]
    dv=[(v,y-c[0]-c[1]*(v-7)) for _,v,y,_ in sw]; ALL.append(dv); f=line(sw[:,1],sw[:,2]); r=la[:,3]-f[0]-f[1]*(la[:,1]-7); b=la[:,3]-c[0]-c[1]*(la[:,1]-7)
    print(n,"true line %+.0f %+.1f, from sweep %+.0f %+.1f | later stops |med| true %.1f, sweep %.1f | "%(c[0],c[1],f[0],f[1],np.median(abs(b)),np.median(abs(r))),"  ".join("%.1f:%+.0f"%x for x in dv),flush=True)
