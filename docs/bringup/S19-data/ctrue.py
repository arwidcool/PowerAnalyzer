# C of the output capacitor from raw samples with the pauses counted (4 or 6 slots each), 1 ms blocks: ramps (with DAC writes) against tails (none)
import numpy as np,sys
from multiprocessing import Pool
def one(n):
    b=np.memmap(f"D:/pio-build/raw/raw-{n}.bin",np.uint8,'r'); k=len(b)//6232; b=b[:k*6232].reshape(k,6232); mvf=((b[:,4184:]>>4&3)==1).any(1); mvf=np.convolve(mvf,np.ones(81),"same")>0; b=b[mvf]; k=len(b); h=b[:,:88].copy().view("<i4")
    F=b[:,4184:].reshape(-1); c=b[:,88:4184].copy().view("<u2").reshape(-1).astype(np.float64); ch=F&7; ok=(F>>4&3)==0; dr=(F>>4&3)==1
    first=dr.copy(); first[1:]&=~dr[:-1]
    t0=np.arange(len(F))*1.25e-6; t1=t0+np.cumsum(first)*4.39*1.25e-6
    Q=800; m=len(F)//Q*Q; R=lambda x:x[:m].reshape(-1,Q)
    vok=R((ch==3)&ok); nv=vok.sum(1); y=R(c)*38.147e-6/.153976; pau=R(first).sum(1); out=[]
    res=[]
    for t in(t0,t1):
        T=R(t); T=T-T.mean(1,keepdims=True); w=vok; sw=np.maximum(w.sum(1),1); mt=(w*T).sum(1)/sw; my=(w*y).sum(1)/sw; res.append((w*(T-mt[:,None])*(y-my[:,None])).sum(1)/np.maximum((w*(T-mt[:,None])**2).sum(1),1e-30))
    V=(vok*y).sum(1)/np.maximum(nv,1); co=np.repeat(h[:,15],2048)[:m].reshape(-1,Q)[:,0]*1e-3
    for r,(g,o) in((0,(.25e-3,0)),(1,(.025*.992929,0)),(2,(2.5*.992689,0))):
        q=R((ch==r)&ok); s=q.sum(1); u=(s>330)&(nv>330)&(V>.5); I=((q*R(c)).sum(1)/np.maximum(s,1)*38.147-50080)*g+co
        out.append(np.c_[np.full(u.sum(),r),V[u],I[u],res[0][u],res[1][u],pau[u]])
    return np.concatenate(out)
if __name__=="__main__":
    N=["MV8-1222","MV9-1222","RS1-1222","RZ12-1222","RZ13-1223","RZ14-1223"]
    with Pool(3) as p: A=np.concatenate(p.map(one,N))
    np.save("D:/pio-build/tmp/ctrue.npy",A); r,V,I,s0,s1,p=A.T
    print("blocks",len(A)); print("C = slope of current over dV/dt, uF. old = time without pauses, new = with")
    for nm,q in(("MID rise ramp (writes)",(r==1)&(p>=6)&(s0>8)),("MID rise tail (none)",(r==1)&(p==0)&(s0>8)),("MID fall ramp",(r==1)&(p>=6)&(s0<-4)),("MID fall tail",(r==1)&(p==0)&(s0<-4)),("HIGH rise ramp",(r==2)&(p>=6)&(s0>30)),("HIGH fall ramp",(r==2)&(p>=6)&(s0<-30)),("HIGH fall tail",(r==2)&(p==0)&(s0<-30))):
        o="%-24s"%nm
        for a,b in((.5,4),(4,8),(8,12),(12,16)):
            z=q&(V>=a)&(V<b); 
            if z.sum()<8: o+=" | %2.0f-%-2.0f n %-4d -              "%(a,b,z.sum()); continue
            o+=" | %2.0f-%-2.0f n %-4d %.2f %.2f @%.0f"%(a,b,z.sum(),np.median(I[z]/s0[z]),np.median(I[z]/s1[z]),np.median(I[z]))
        print(o)
