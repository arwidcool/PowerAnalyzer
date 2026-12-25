# score replays with the zero line made by the replay's own start-up sweep (first 33 s of each record), as the unit does it, on one curve
import numpy as np,io,contextlib,sys
src=open("lowzero_score.py",encoding="utf-8").read().split("if __name__")[0]; g={"__file__":"lowzero_score.py","__name__":"m"}; exec(compile(src,"s","exec"),g)
import subprocess
MV=np.array([1,5,9,13,11,7,3,.5]); DEV={"26385":np.array([-11,7,0,11,-22,-7,-4,3]),"26362":np.array([-11,7,0,11,-22,-7,-18,3]),"26371":np.array([-11,7,0,11,-22,-7,-4,3])}
def line(x,y):
    P=np.diag([1/150.,1/20.]); w=np.ones(len(x)); X=np.c_[np.ones(len(x)),x-7]
    c=np.zeros(2)
    for _ in range(40): c=np.linalg.solve(X.T@(X*w[:,None]/225)+P.T@P,X.T@(y*w/225)); r=abs(y-X@c); w=np.minimum(1,25/np.maximum(r,1e-9))
    return c
A=[];ALLR=[]
for n in sys.argv[2:]:
    zc=sys.argv[1]; key=zc[4:9]
    with contextlib.redirect_stdout(io.StringIO()): g["readings"](n,zc)
    d=np.genfromtxt("D:/pio-build/jfit/lz-%s.csv"%n,delimiter=","); on=[float(l.split()[0]) for l in open("D:/pio-build/raw/raw-%s.bin.ev"%n) if "OUTP ON" in l][0]
    s=d[(d[:,0]<on)&np.isfinite(d[:,4])]; X=[];Y=[]
    for u in np.unique(s[:,3]):
        q=s[(s[:,3]==u)&(s[:,2]>=1.05)]
        if len(q)<10: continue
        k=np.argmin(abs(MV-np.median(q[:,1])))
        if abs(MV[k]-np.median(q[:,1]))<.05: X.append(MV[k]); Y.append(q[:,4].mean()-DEV[key][k])
    X,Y=np.array(X),np.array(Y)
    if len(X)<6: print(n,"no sweep",len(X)); continue
    c=line(X,Y); e=[]
    for u in np.unique(d[:,3]):
        q=d[(d[:,3]==u)&(d[:,2]>=3)&np.isfinite(d[:,4])&(d[:,0]>on+1.6)]
        if len(q)>=10: v=np.median(q[:,1]); e.append((v,q[:,4].mean()-c[0]-c[1]*(v-7))); pv=d[d[:,3]<u]; pv=pv[-1,1] if len(pv) else 0; ALLR.append((int("".join(c for c in n[:5] if c.isdigit()))+(100 if n[0]=="R" else 0),v,e[-1][1],q[:,0].mean(),pv,len(q)))
    e=np.array(e); A+=list(e[:,1]); print("%s sweep %+.0f nA %+.1f nA/V, stops left %.0f rms | mean %+.1f median size %.1f 90 %% %.1f worst %.1f"%(n,c[0],c[1],(Y-c[0]-c[1]*(X-7)).std(),e[:,1].mean(),np.median(abs(e[:,1])),np.quantile(abs(e[:,1]),.9),abs(e[:,1]).max()))
np.save("D:/pio-build/tmp/resid385.npy",np.array(ALLR));A=np.abs(A); print("ALL %s: n %d median %.1f 90 %% %.1f worst %.1f"%(sys.argv[1],len(A),np.median(A),np.quantile(A,.9),A.max()))
