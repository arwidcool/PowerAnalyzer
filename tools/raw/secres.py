# secres.py <resid.csv> <cap.bin> [maxsteps]: residual mean by time after each step (every 1 ms bin used)
import csv,os,sys,numpy as np
f,bin_=sys.argv[1],sys.argv[2]; mx=int(sys.argv[3]) if len(sys.argv)>3 else 999
r=np.array([[float(x[4]),int(x[5])] for x in list(csv.reader(open(f)))[1:]])
ev=[l.split() for l in open(bin_+".ev")]; bpm=os.path.getsize(bin_)/len(r)
cut=[int(int(e[1])/bpm) for e in ev]+[len(r)]
ks=[(20,300),(300,1000),(1000,2000),(2000,2800),(3000,6000),(6000,10000),(10000,20000),(20000,47000)]
print("step      "+" ".join(f"{a/1000:g}-{b/1000:g}s".rjust(8) for a,b in ks))
n=0
for j,e in enumerate(ev):
    a,b=cut[j],cut[j+1]
    if b-a<2000 or e[2]!="con" or e[3]!="vout": continue
    def m(x0,x1):
        s=r[a+x0:min(a+x1,b)]; s=s[s[:,1]==1][:,0]; return np.mean(s) if len(s)>50 else np.nan
    print(f"{e[4]:>7} V "+" ".join(f"{m(*k):+8.0f}" for k in ks)); n+=1
    if n>=mx: break
