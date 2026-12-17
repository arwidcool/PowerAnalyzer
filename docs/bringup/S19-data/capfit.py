# Fit the capacitor soaking to capsoak.py runs: i = sum Ck (V - vk)/tauk, vk follows the measured V with tauk.
#   capfit.py A.csv [CHECK.csv ...]   fit on A with one offset per voltage, the rest only checked
import sys,numpy as np
from scipy.optimize import nnls
TAU=[.02,.06,.2,.6,2.,6.,20.]
def load(fn):
    ev=[];D=[]
    for l in open(fn):
        if l[0]=="#": a=l.split(); ev.append((float(a[1]),float(a[2])))
        elif l.strip(): D.append([float(x) for x in l.split(",")])
    return ev,np.array(D)
def basis(t,V):
    X=np.zeros((len(t),len(TAU)))
    for k,T in enumerate(TAU):
        v=V[0]
        for i in range(1,len(t)):
            h=t[i]-t[i-1]; a=np.exp(-h/T); s=(V[i]-V[i-1])/h    # V straight between readings
            v0=v; v=V[i]-s*T+(v0-V[i-1]+s*T)*a
            X[i,k]=(v-v0)/h                                     # charge into the branch over the reading, per second
    return X
def use(t,V,y):
    m=np.ones(len(t),bool); dv=np.abs(np.diff(V,prepend=V[0])); m&=dv<.004; m[1:]&=dv[:-1]<.02
    for i in range(3,len(y)): 
        if y[i]<-5 and np.ptp(y[i-3:i+1])<.05: m[i-3:i+1]=False   # the reading is at its floor
    return m
def seg(ev,t): return np.searchsorted([e[0] for e in ev],t)
ev,D=load(sys.argv[1]); t,V,y=D[:,0],D[:,2],D[:,3]; X=basis(t,V); m=use(t,V,y); g=seg(ev,t)
O=np.eye(len(ev)+1)[g]; w=1/(.6+.02*np.abs(y)); A=np.c_[X,O,-O]*w[:,None]
c=nnls(A[m],(y*w)[m],maxiter=10000)[0]; c=c[:len(TAU)]
print("branch uF: "+"  ".join(f"{T:g}s {k:.4f}" for T,k in zip(TAU,c)))
for fn in sys.argv[1:]:
    ev,D=load(fn); t,V,y=D[:,0],D[:,2],D[:,3]; p=basis(t,V)@c; r=y-p; m=use(t,V,y); v=0; print(fn)
    for j,(te,vn) in enumerate(ev):
        end=ev[j+1][0] if j+1<len(ev) else t[-1]; s=[]; q=m&(t>te+12)&(t<end); o=r[q].mean()
        for a,b in((.04,.07),(.07,.1),(.1,.2),(.2,.4),(.5,1),(1,2),(3,5),(10,20)):
            q=m&(t>te+a)&(t<te+b)
            if q.any(): s.append(f"{a:g}s {y[q].mean()-o:+.2f}>{r[q].mean()-o:+.2f}")
        print(f" {v:g}->{vn:g} V  rest {o:+.2f} | "+"  ".join(s)); v=vn
