# does the leftover error of the same run repeat? per stop from 3 s, own line out
import io,contextlib,numpy as np,itertools,sys
src=open("lowzero_score.py",encoding="utf-8").read().split("if __name__")[0]; g={"__file__":"lowzero_score.py","__name__":"m"}; exec(compile(src,"s","exec"),g)
S={}
for n in sys.argv[2:]:
    with contextlib.redirect_stdout(io.StringIO()): d=np.array(g["readings"](n,sys.argv[1]),dtype=float)
    E=[l.split() for l in open("D:/pio-build/raw/raw-%s.bin.ev"%n)]; T=[float(l[0]) for l in E if "vout" in l]; o={}
    for k,(a,b) in enumerate(zip(T,T[1:]+[1e9])):
        for nm,lo in (("3s",3),("1s",1)):
            q=d[(d[:,0]>=a)&(d[:,0]<b)&(d[:,2]>=lo)&(d[:,2]<(1e9 if lo==3 else 3))&np.isfinite(d[:,4])]
            if len(q)>=8: o[(k,nm)]=(q[:,1].mean(),q[:,4].mean(),q[:,4].std()/np.sqrt(len(q)))
    S[n]=o; print(n,len(o),"line",d.shape,flush=True)
for nm in ("3s","1s"):
    for a,b in itertools.combinations(S,2):
        K=[k for k in S[a] if k in S[b] and k[1]==nm and S[a][k][0]>.02]; v=np.array([S[a][k][0] for k in K]); x=np.array([S[a][k][1] for k in K]); y=np.array([S[b][k][1] for k in K])
        G=np.c_[np.ones(len(v)),v-7]; x=x-G@np.linalg.lstsq(G,x,rcond=None)[0]; y=y-G@np.linalg.lstsq(G,y,rcond=None)[0]
        print(nm,a[:4],b[:4],"stops",len(K),"rms %.1f and %.1f, difference %.1f, correlation %.2f"%(x.std(),y.std(),(x-y).std(),np.corrcoef(x,y)[0,1]))
        if nm=="3s": print("   "+" ".join("%.1fV%+.0f/%+.0f"%z for z in zip(v,x,y)))
