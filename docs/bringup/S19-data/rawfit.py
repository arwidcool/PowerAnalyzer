# capacitor and soaking from 1 ms means of every sample: rawfit.py BIN.npz
import sys,numpy as np
from scipy.signal import lfilter
from scipy.optimize import nnls
z=np.load(sys.argv[1]); V,I,low,ev=z["V"],z["I"],z["low"],z["ev"]; n=len(V); h=1e-3; TAU=[.005,.02,.06,.2,.6,2.,6.,20.]
def br(V,T): a=1-np.exp(-h/T); v=lfilter([a],[1,-(1-a)],V,zi=[(1-a)*V[0]])[0]; return np.diff(v,prepend=V[0])/h
X=np.c_[np.diff(V,prepend=V[0])/h,np.array([br(V,T) for T in TAU]).T]
g=np.searchsorted(ev[:,0],np.arange(n),side="right")
t0=[int(e) for e in ev[:,0]]+[n]
for j in range(len(ev)):
    a,b=t0[j],t0[j+1]; v0=V[a-60:a-2].mean() if a>60 else V[:20].mean(); base=I[b-600:b-50].mean()
    print(f"{v0:6.3f}->{ev[j][1]:5.1f} rest {base:+6.2f} uA |",end=""); Q=0
    for lo,hi in((0,5),(5,10),(10,20),(20,40),(40,70),(70,100),(100,200)):
        s=slice(a+lo,a+hi); Q+=(I[s]-base).sum()*1e-3; print(f" {hi}ms V{V[a+hi-1]:.3f} {(I[s]-base).mean():+.0f}uA L{low[s].mean():.1f}",end="")
    print(f" | charge {Q:.1f} uC / {V[a+199]-v0:.3f} V = {Q/(V[a+199]-v0):.2f} uF")
np.savez("D:/pio-build/tmp/fitx.npz",X=X,g=g)
