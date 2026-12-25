# leftover after each step, mean of three identical runs, own line (from 3 s) out of each run
import io,contextlib,numpy as np,sys
src=open("lowzero_score.py",encoding="utf-8").read().split("if __name__")[0]; g={"__file__":"lowzero_score.py","__name__":"m"}; exec(compile(src,"s","exec"),g)
B=[(.1,.3),(.3,.5),(.5,1),(1,2),(2,3),(3,5),(5,8)]; A=[]
for n in sys.argv[2:]:
    with contextlib.redirect_stdout(io.StringIO()): d=np.array(g["readings"](n,sys.argv[1]),dtype=float)
    T=[float(l.split()[0]) for l in open("D:/pio-build/raw/raw-%s.bin.ev"%n) if "vout" in l]; M=[]
    for a,b in zip(T,T[1:]+[1e9]):
        k=d[(d[:,0]>=a)&(d[:,0]<b)&np.isfinite(d[:,4])]; s=k[k[:,2]>=1]
        M.append([s[:,1].mean() if len(s) else np.nan]+[k[(k[:,2]>=x)&(k[:,2]<y)][:,4].mean() if ((k[:,2]>=x)&(k[:,2]<y)).any() else np.nan for x,y in B])
    M=np.array(M); q=np.isfinite(M[:,6])&(M[:,0]>.02); G=np.c_[np.ones(q.sum()),M[q,0]-7]; c=np.linalg.lstsq(G,M[q,6],rcond=None)[0]; M[:,1:]-=(c[0]+c[1]*(M[:,0]-7))[:,None]; A.append(M)
A=np.array(A); m=A.mean(0); pv=np.r_[0,m[:-1,0]]; np.savez("D:/pio-build/tmp/rep.npz",A=A)
print("prev   now    step | "+" ".join("%5g-%g"%b for b in B))
for p,r in zip(pv,m): print("%5.2f %5.2f %+6.2f | "%(p,r[0],r[0]-p)+" ".join("%+7.0f"%x for x in r[1:]))
ok=np.isfinite(m[:,4])&(m[:,0]>.02)&np.isfinite(pv); st=(m[:,0]-pv)[ok]
for i,b in enumerate(B):
    y=m[ok,i+1]; e=np.nanstd(A[:,ok,i+1]-m[ok,i+1],axis=0,ddof=1); f=np.isfinite(y)
    print(b,"n %d repeatable rms %.1f, run to run %.1f, corr with step %.2f, |step| %.2f, mean up %+.1f down %+.1f"%(f.sum(),np.sqrt(np.mean(y[f]**2)),np.sqrt(np.nanmean(e**2)),np.corrcoef(st[f],y[f])[0,1],np.corrcoef(abs(st[f]),y[f])[0,1],y[f&(st>0)].mean(),y[f&(st<0)].mean()))
