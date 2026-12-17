# the display rule on the cached ms data with the hysteresis model
import os,sys,numpy as np
sys.argv=["x"]; exec(open("hystfit2.py",encoding="utf-8").read().split('if __name__')[0])
TS=[.02,.06,.2,.6,2.,6.,20.]; TP=[.02,.06,.2,.6]; W=3.; AL=.03
r,x,Q,R=fit([(0,TS),(W,TP)],AL); table(x,Q,R); print("rms",round(r,3),"nF",[round(v*1000) for v in x])
def sim(d,q,g1,g2,t2,RC,PM=.1,AC=.3,detail=False):
    V,I,cnt,tot,Z=d["V"],d["I"],d["cnt"],d["tot"],d["Z"]; n=len(V); dq=x@q; ch=np.zeros(n); out=np.zeros(n)
    tail=0;after=0;N=0;hold=p1=p2=last=0.;lV=lVc=V[0];pc=0.;s1=s2=0.
    for i in range(1,n):
        dV=V[i]-lV; lV=V[i]; mv=abs(dV)>1e-3; tail=200 if mv else max(tail-1,0); vc=V[i]-dV*lag/h; m=dq[i]
        if tail: m+=(vc-lVc)*C/h
        lVc=vc; s1=s1*np.exp(-1/15)+(abs(dV)*g1 if mv else 0); s2=s2*np.exp(-1/t2)+(abs(dV)*g2 if mv else 0)
        have=tot[i]>0; low=cnt[0][i]>0 and cnt[0][i]==tot[i]; xx=I[i]; mixed=tail and (cnt[:,i]>0).sum()>1
        mean=xx/2+last/2 if tail else xx
        clip=low and (xx<=Z[i]+1.5 or (tail and hold+m-abs(m-pc)<Z[i])); after=RC if clip else max(after-1,0)
        if not have or clip or (after and tail) or mixed: na=hold; last=xx if have and not clip else hold+m
        else:
            last=xx; na=mean-m
            if not tail: hold+=(p2-hold)/8; p2=p1; p1=na; N=0
            else:
                r2=cnt[2][i]+cnt[2][i-1]>0; r1=cnt[1][i]+cnt[1][i-1]>0
                b=(2000 if r2 else 20 if r1 else 2)+max(abs(m),abs(pc))*PM+abs(m-pc)*AC+s1+s2
                if abs(na-hold)<b: na=hold; N=0
                elif N<1: N+=1; na=hold
                else: hold=p1=p2=na; N+=1
        pc=m; out[i]=na
    return out
def score(*a,show=False):
    T=[]
    for k,(nm,d) in enumerate(D):
        o=sim(d,Q[k],*a); e=d["e"]
        for j in range(len(e)-1):
            s=o[e[j]:e[j+1]]; rest=0; w=s; m100=max((w[q:q+100].mean() for q in range(0,600,50)),key=abs); T.append((abs(w[np.argmax(abs(w))]),abs(m100)))
            if show: print(f"{nm}{d['V'][e[j]-2]:6.1f}>{d['V'][e[j+1]-5]:5.1f} ms {w[np.argmax(abs(w))]:+.1f} 100ms {m100:+.1f}",end=" | ")
    T=np.array(T); return T.max(0).round(1),(T>6).sum(0),np.percentile(T,90,axis=0).round(1)

for a in ((0,0,60,6),(20,0,60,6),(20,4,60,6)): z=score(*a); print(a,"worst ms/100ms",z[0],"over 6:",z[1],"p90",z[2],flush=True)
score(20,0,60,6,show=True); print()
for nm,j in (("h2",9),("h2",5),("new",1)):
    k=[a for a,_ in D].index(nm); d=D[k][1]; o=sim(d,Q[k],20,0,60,6); e=d["e"][j]; w=[i for i in range(e,e+150) if abs(o[i])>8][:14]
    print(nm,j,[(i-e,round(d["V"][i],3),round(d["I"][i]),round(o[i]),list(map(int,d["cnt"][:,i]))) for i in w])
