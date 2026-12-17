# charge per ms against OUT+ at the edges of that ms (filtered over 2^S samples): edgefit.py RAW.npz ...
import sys,numpy as np
from scipy.signal import lfilter
src=open("stepsim.py",encoding="utf-8").read().split("X=[]")[0]; T=[.02,.06,.2,.6,2.,6.,20.]; B=[.390,.486,.491,.577,.279,.789,0]; h=1e-3
def load(fn):
    g={}; sys.argv=["x",fn]; exec(src,g); z=np.load(fn); c,f,ix=z["c"],z["f"],z["i"]; q=((f&7)==3)&((f>>4)==0); x=c[q]*(2.5/65536/.153976); b=(ix[q]-ix[0])//800
    return g,x,b,ix[0]
if __name__=="__main__":
    L=[load(a) for a in sys.argv[1:]]
    for S in(2,3,4,5,6):
        R=[]
        for g,x,b,_ in L:
            V,I,cnt,tot,e=g["V"],g["I"],g["cnt"],g["tot"],g["e"]; n=len(V); a=2.**-S; y=lfilter([a],[1,-(1-a)],x,zi=[(1-a)*x[0]])[0]; E=np.zeros(n); E[b[b<n]]=y[b<n]
            u=V+.03*V*V; v=[u[0]]*7; s=np.zeros(n)
            for i in range(1,n):
                for k in range(7): d=(u[i]-v[k])*(1-np.exp(-h/T[k])); v[k]+=d; s[i]+=d*B[k]/h
            d=np.diff(E,prepend=E[0])/h
            for j in range(len(e)-1):
                for i in range(e[j]+2,e[j]+60):
                    if tot[i]>300 and d[i]>0 and I[i]>20: R.append((sum((cnt[k][i]>0)*2**k for k in range(3)),i-e[j],I[i]-s[i],d[i],d[i]-d[i-1],tot[i]))
        A=np.array(R); 
        if S==2: print("offset of the bins: mean-V check", np.abs(L[0][0]["V"][5]-L[0][1][L[0][2]==5].mean())<1e-3)
        o=[]
        for q in(A[:,0]==1,A[:,0]==2,A[:,0]==4,np.isin(A[:,0],(1,2,4)),~np.isin(A[:,0],(1,2,4))):
            y=A[q,2]; X=A[q][:,3:5]; w=1/(5+.01*np.abs(y)); a=np.linalg.lstsq(X*w[:,None],y*w,rcond=None)[0]; r=y-X@a; o.append(f"C {a[0]:.2f} lag {-a[1]/a[0]*1e3:+.0f}us rms {r.std():.1f} worst {np.abs(r).max():.0f}")
        print(f"1/{2**S}: LOW {o[0]} | MID {o[1]} | HIGH {o[2]} | all pure {o[3]} | mixed ms {o[4]}")
