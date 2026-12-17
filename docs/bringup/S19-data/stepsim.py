# the per-millisecond capacitor correction, tried on a raw recording: stepsim.py RAW.npz
import sys,re,numpy as np
from scipy.signal import lfilter
from scipy.optimize import nnls
L=2.5/65536; h=1e-3; TAU=[.02,.06,.2,.6,2.,6.,20.]
T=np.array([[float(x) for x in l.split()[1:5]] for l in open("D:/pio-build/tmp/zl.txt",encoding="utf-8",errors="replace") if re.match(r"\s*\d+\s+\d+\.\d\d\s+-?\d+\s+-?\d+\s+-?\d+",l)])
z=np.load(sys.argv[1]); c,f,ix,ev=z["c"].astype(float),z["f"],z["i"],z["ev"]; i0=ix[0]; b=((ix-i0)//800).astype(int); n=b[-1]+1; ok=(f&0x30)==0; ch=f&7
cnt=np.array([np.bincount(b[ok&(ch==k)],minlength=n) for k in range(4)]); s=np.array([np.bincount(b[ok&(ch==k)],c[ok&(ch==k)],minlength=n) for k in range(4)])
m=s/np.maximum(cnt,1); V=m[3]*L/.153976*(1-685e-6)
I=np.zeros(n); raw0=(m[0]*L-.05)/4000*1e6
for k,g,gain,off in((0,4e3,1.024357,.128),(1,40.,.992929,15.439),(2,.4,.992689,2120.)): I+=cnt[k]*((m[k]*L-.05)/g*1e6*gain+off-np.interp(V,T[:,0],T[:,k+1])/1e3)
tot=cnt[:3].sum(0); I/=np.maximum(tot,1); e=[int((x[0]-i0)/800) for x in ev]+[n]
dV=np.diff(V,prepend=V[0]); Im=.5*(I+np.r_[I[0],I[:-1]])          # same centre as the difference of two voltage means
X=[]
for t in TAU: a=1-np.exp(-h/t); v=lfilter([a],[1,-(1-a)],V,zi=[(1-a)*V[0]])[0]; X.append(np.diff(v,prepend=V[0])/h)
X=np.array(X).T; floor=(cnt[0]>0)&(raw0<-11.5); g=np.searchsorted(e[:-1],np.arange(n),side="right")
q=(np.abs(dV)<2e-4)&~floor&(tot>0)&(cnt[0]==tot); 
for j in range(len(e)-1): q[max(e[j]-2,0):e[j]+45]=False
O=np.ones((n,1)); A=np.c_[X,O,-O]; C=nnls(A[q],Im[q],maxiter=20000)[0]; k=C[:len(TAU)]; o=np.full(len(e),C[len(TAU)]-C[-1]); print("branches uF",dict(zip(TAU,k.round(3))),"rest",o.round(2))
soak=X@k
for j in (1,2,4): # C of the fast part from each rising ramp
    a,b2=e[j]-3,e[j]+60; [print("   +%3d ms V %.3f read %8.1f cap %8.1f left %7.1f"%(i-e[j],V[i],Im[i]-o[0],47.3*dV[i]/h+soak[i],Im[i]-o[0]-47.3*dV[i]/h-soak[i])) for i in list(range(e[j]+1,e[j]+31))+list(range(e[j]+31,e[j]+90,6)) if j in(1,4)]; print("C from ramp",j,round((Im[a:b2]-soak[a:b2]-o[g[b2]]).sum()*h/(V[b2-1]-V[a-1]),3),"uF")
C0=float(sys.argv[2]) if len(sys.argv)>2 else 47.
def run(win,hold):
    r=Im-o[0]-soak-C0*dV/h; out=r.copy(); last=0.
    for i in range(n):
        cap=abs(C0*dV[i]/h)+abs(soak[i])
        if floor[i] or tot[i]<40 or (hold and cap>20 and abs(r[i]-last)<.06*cap+5): out[i]=last
        elif hold and cap>20 and i and abs(C0*dV[i-1]/h)>20*cap: out[i]=last
        else: out[i]=r[i]; last=last+(r[i]-last)*.2 if cap<20 else last
    w=n//win; return out[:w*win].reshape(w,win).mean(1),V[:w*win].reshape(w,win)[:,-1]
for hold in (0,1):
  for win in (10,100):
    y,v=run(win,hold); print("hold" if hold else "plain",win,"ms windows: "," | ".join(f"{ev[j][1]:g}V "+" ".join(f"{x:+.1f}" for x in y[e[j]//win:e[j]//win+(8 if win==10 else 5)])+f" .. {np.abs(y[e[j]//win+5:(e[j+1]-1)//win]).max():.1f}" for j in range(1,len(e)-1)))
