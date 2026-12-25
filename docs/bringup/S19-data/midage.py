# MID error against current AND time in the fall, small falls: is it the current, the slope, or time since the fall began?
import numpy as np
A=np.load("D:/pio-build/tmp/level.npy"); V,I,X,R=A.T; K=1/(25*38.147*.992929e-3)
x0=np.zeros(len(V))
for b in range(15):
    g=(V>=b)&(V<b+1); z=g&(abs(I)<40); x0[g]=np.median(X[z]) if z.sum()>7 else np.nan
e=(X-K*I-x0)/K
# consecutive points of one fall: start when I drops under -60, count points
br=np.r_[True,(abs(np.diff(V))>.3)|(np.diff(R)!=0)|(np.diff(np.sign(I+60))!=0)]; idx=np.arange(len(V)); st=np.maximum.accumulate(np.where(br,idx,0)); age=idx-st
f=(I<-60)&(I>-1250)&np.isfinite(e)
print("median error uA by age in the fall (0.64 ms points) and current; V 6..15")
for lo,hi in((-250,-60),(-450,-250),(-650,-450),(-850,-650),(-1050,-850)):
    o="%5d..%5d "%(lo,hi)
    for a,b in((0,2),(2,4),(4,8),(8,16),(16,32),(32,64),(64,200)):
        q=f&(I>=lo)&(I<hi)&(age>=a)&(age<b)&(V>6); o+=" %4.0f(%3d)"%(np.median(e[q]),q.sum()) if q.sum()>4 else "    -     "
    print(o)
