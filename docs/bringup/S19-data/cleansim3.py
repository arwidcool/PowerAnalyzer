# display rule 3: allowance (slack) per volt moved, fading with 3 time constants; what exceeds it is shown (d - b^2/d). Tested with and without an added load
import sys,itertools,numpy as np
exec(open("hystfit2.py",encoding="utf-8").read().split('if __name__')[0])
TS=[.02,.06,.2,.6,2.,6.]; TP=[.02,.06,.2,.6]; W=3.; AL=.03
r,x,Q,R=fit([(0,TS),(W,TP)],AL); X=[round(v*1000) for v in x]; print("rms",round(r,3),"nF",X)
x=np.array(X)/1000
PRE=[]
for k,(nm,d) in enumerate(D):
    V=d["V"]; dV=np.diff(V,prepend=V[0]); vc=V-dV*lag/h; PRE.append((dV,np.diff(vc,prepend=vc[0])*C/h,x@Q[k]))
def sim(k,G,TAU,BM=100.,BH=2000.,PM=.1,AC=.3,RC=6,load=None):
    d=D[k][1]; V,I,cnt,tot,Z=d["V"],d["I"]+(0 if load is None else load),d["cnt"],d["tot"],d["Z"]; dV,mc,ms=PRE[k]; n=len(V); out=np.zeros(n); f=np.exp(-1/np.array(TAU)); s=np.zeros(len(G)); G=np.array(G)
    tail=after=N=0; hold=p1=p2=last=pc=0.; lo=(cnt[0]>0)&(cnt[0]==tot); top=np.where(cnt[2]>0,2,np.where(cnt[1]>0,1,0)); mix=(cnt>0).sum(0)>1
    for i in range(1,n):
        mv=abs(dV[i])>1e-3; tail=200 if mv else max(tail-1,0); m=ms[i]+(mc[i] if tail else 0); xx=I[i]
        clip=lo[i] and (xx<=Z[i]+1.5 or (tail and hold+m-abs(m-pc)<Z[i])); after=RC if clip else max(after-1,0)
        if mv: s=s*f+abs(dV[i])*G
        elif not clip: s=s*f
        S=s.sum(); mean=xx/2+last/2 if tail else xx
        if tot[i]==0 or clip or (after and tail) or (mix[i] and tail): na=hold; last=xx if tot[i] and not clip else hold+m
        else:
            last=xx; q=mean-m
            if S<.03 and not tail: na=q; hold+=(p2-hold)/8; p2=p1; p1=q; N=0
            else:
                t=max(top[i],top[i-1]); b=S+((BH if t==2 else BM if t else 0)+max(abs(m),abs(pc))*PM+abs(m-pc)*AC if tail else 0)
                e=q-hold
                if abs(e)<=b: na=hold; N=0
                elif tail and N<1: N+=1; na=hold
                else: na=hold+e-b*b/e; N+=1
        pc=m; out[i]=na
    return out
def score(*a,show=False,**kw):
    T=[]
    for k,(nm,d) in enumerate(D):
        o=sim(k,*a,**kw); e=d["e"]
        for j in range(len(e)-1):
            s=o[e[j]:e[j+1]]; cs=np.cumsum(np.r_[0,s]); w100=(cs[100:]-cs[:-100])/100; w20=(cs[20:]-cs[:-20])/20; t=[w100[np.argmax(abs(w100))],w20[np.argmax(abs(w20))],s[np.argmax(abs(s))]]; T.append(np.abs(t))
            if show: print(f"{nm}{d['V'][e[j]-2]:6.1f}>{d['V'][e[j+1]-5]:5.1f}",*[f"{v:+.2f}" for v in t],end=" | ")
    T=np.array(T); return T.max(0).round(2),np.percentile(T,90,axis=0).round(2),(T[:,0]>.5).sum()
if __name__=="__main__":
    res=[]
    for g1,g2,g3,t3 in itertools.product((20,50),(3,8),(0,.3,.8),(400,900)):
        a=((g1,g2,g3),(12,60,t3)); z=score(*a); res.append((z[0][0]+z[1][0]*2,a,z)); 
    res.sort(key=lambda r:r[0])
    for r in res[:4]+res[-1:]: print(r[1],"worst 100/20/1 ms",r[2][0],"p90",r[2][1],"steps over 0.5:",r[2][2])
    a=res[0][1]; score(*a,show=True); print()
    # a load that appears with the step: 1 V/(R) ohmic, how soon is it shown right
    for R_,nm in ((1e6,"1M"),(1e5,"100k"),(1e3,"1k")):
        out=[]
        for k in (4,5):
            d=D[k][1]; L=d["V"]/R_*1e6; keep=d["tot"]>0; o=sim(k,*a,load=L)-sim(k,*a)*0-L; e=d["e"]
            for j in range(1,len(e)-1): out.append([abs(o[e[j]+q:e[j]+q+100].mean())/max(L[e[j]+q+50],.1)*100 for q in (50,150,300,600,1000)])
        print("ohmic load",nm,"worst % off in 100 ms at 50,150,300,600,1000 ms",np.max(out,0).round(1),"median",np.median(out,0).round(2))
