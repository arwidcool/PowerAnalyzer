# zcurve.py nodes.txt curve.txt out.txt : what the board's zero table really gives, every 5 mV: the saved nodes and the arch of each segment
# (the same least squares as zput.py, so the same numbers as `cal za`). For lowzero_score.py: straight lines between nodes are up to 200 nA off.
# The curve comes from raw records, OUT+ without its calibration. The board looks up its zero after it: cal ldo -685 ppm, -71 uV at the pin (26.360).
import numpy as np,sys
N=np.loadtxt(sys.argv[1]); C=np.loadtxt(sys.argv[2]); C[:,0]=np.maximum(0,C[:,0]*(1-685e-6)-.461); ax=N[:,0]; KEEP=lambda v:3240<v<3380
C=np.r_[[[0,N[0,1]]],C[C[:,0]>0],[[15300,C[-1,1]+np.polyfit(C[-4:,0],C[-4:,1],1)[0]*(15300-C[-1,0])]]]; want=lambda v:np.interp(v,C[:,0],C[:,1])
o=[]
for (a,p),(b,q) in zip(N,N[1:]):
    x=np.arange(a+5,b,5.0); g=(0,0)
    if len(x)>=2 and not KEEP(a) and not KEEP(b):
        t=(x-a)/(b-a); r=want(x)-(want(a)+(want(b)-want(a))*t); G=np.c_[4*t*(1-t),4*t*(1-t)*(1-2*t)]; c,*_=np.linalg.lstsq(G,r,rcond=None); g=np.round(np.clip(c,-508,508)/4)*4
    o.append((a,p))
    if q-p<20000:   # not across the bias jump
        for v in x: t=(v-a)/(b-a); o.append((v,p+(q-p)*t+4*t*(1-t)*(g[0]+g[1]*(1-2*t))))
o.append(tuple(N[-1])); np.savetxt(sys.argv[3],o,fmt="%.1f"); print(len(o),"points")
