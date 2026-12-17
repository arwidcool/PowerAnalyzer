# the firmware's CapLogic, step by step, on raw recordings: cleansim.py RULE C_uF LAG_us RAW.npz ...    RULE 0 = as 26.126, N = a change must last N steps
import sys,numpy as np
src=open("stepsim.py",encoding="utf-8").read().split("X=[]")[0]
rule,C,lag=int(sys.argv[1]),float(sys.argv[2]),float(sys.argv[3])*1e-6; files=sys.argv[4:]; show="show" in files; files=[f for f in files if f!="show"]
import os; NEW=int(os.environ.get('NEW','0')); CL=float(os.environ.get('CL','1')); RC=int(os.environ.get('RC','2')); after=0; F=float(os.environ.get("FAST","0")); TF=float(os.environ.get("TF","0.003")); BM=float(os.environ.get("BM","2")); BH=float(os.environ.get("BH","2")); AC=float(os.environ.get("AC","0")); PM=float(os.environ.get("PM",".04")); T=[.02,.06,.2,.6,2.,6.,TF]; B=[.390,.486,.491,.577,.279,.789,F]; h=1e-3
for fn in files:
    g={}; sys.argv=["x",fn]; exec(src,g); V,I,cnt,tot,r0,e=g["V"],g["I"],g["cnt"],g["tot"],g["raw0"],g["e"]
    n=len(V); u=V+.03*V*V; v=[u[0]]*7; lV=lVc=V[0]; tail=0; after=0; last=hold=na=p1=p2=0.; N=0; out=np.zeros(n); cap=np.zeros(n); tl=np.zeros(n); a=[1-np.exp(-h/t) for t in T]
    for i in range(1,n):
        q=0.
        for k in range(7): d=(u[i]-v[k])*a[k]; v[k]+=d; q+=d*B[k]
        dV=V[i]-lV; lV=V[i]; tail=200 if abs(dV)>1e-3 else max(tail-1,0); vc=V[i]-dV*lag/h
        if tail: q+=(vc-lVc)*C
        lVc=vc; m=q/h; cap[i]=m; tl[i]=tail; have=tot[i]>0; low=cnt[0][i]>0 and cnt[0][i]==tot[i]; fl=low and r0[i]<-11; x=I[i]
        mean=x/2+last/2 if tail else x
        mixed=rule and tail and (cnt[0][i]>0)+(cnt[1][i]>0)+(cnt[2][i]>0)>1
        Zf=-11-np.interp(V[i],g["T"][:,0],g["T"][:,1])/1e3
        clip=low and (x<=Zf+1 or (tail and hold+m-abs(m-cap[i-1])*CL<Zf)); after=RC if clip else max(after-1,0)
        if not have or (NEW and (clip or after>0 and tail)) or (not NEW and ((fl and m<=0) or (tail and low and m<-2))) or mixed: na=hold; last=x if NEW and not clip and have else hold+m
        else:
            last=x; na=mean-m
            if not tail:
                if AC: hold+=(p2-hold)/8; p2=p1; p1=na
                else: hold+=(na-hold)/8
                N=0
            else:
                r2=cnt[2][i]+cnt[2][i-1]>0; r1=cnt[1][i]+cnt[1][i-1]>0; b=(BH if r2 else BM if r1 else 2)+max(abs(m),abs(cap[i-1]))*PM+abs(m-cap[i-1])*AC
                if abs(na-hold)<b: na=hold; N=0
                elif rule and N<rule-1: N+=1; na=hold
                else: hold=na
        out[i]=na
    print(fn.split("/")[-1])
    for j in range(len(e)-1):
        s=slice(e[j],min(e[j]+400,e[j+1])); o=out[s]; rest=np.median(out[e[j+1]-300:e[j+1]]); w=np.abs(o-rest)
        print(f"  to {V[e[j+1]-5]:5.2f} V  worst ms {o[np.argmax(w)]-rest:+9.1f}  at {np.argmax(w):3d}  100 ms windows "+" ".join(f"{o[k:k+100].mean()-rest:+.1f}" for k in range(0,400,100)))
        if show:
            for k in range(0,60):
                if w[k]>8: i=e[j]+k; print(f"      ms {k} V {V[i]:.4f} I {I[i]:+.1f} cap {cap[i]:+.1f} shown {out[i]:+.1f} n {cnt[0][i]} {cnt[1][i]} {cnt[2][i]}")
