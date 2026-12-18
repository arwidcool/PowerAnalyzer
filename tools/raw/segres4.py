# segres4.py <rawfit4 resid.csv> <cap.bin> [col]: per voltage step, the mean of every 1 ms bin of the residual (col 4)
# or of another column (2 raw, 6 soak model) by time after the step. Light glue: the fit itself is rawfit4 (Rust).
import sys,numpy as np
f,evf=sys.argv[1],sys.argv[2]; col=int(sys.argv[3]) if len(sys.argv)>3 else 4
d=np.genfromtxt(f,delimiter=",",skip_header=1,usecols=(0,1,col,5),filling_values=np.nan)
import os
import os as _o
ev=[l.split() for l in open(evf+".ev")]; bpm=os.path.getsize(evf)/len(d)
ev=[(int(e[1])/bpm/1000,e[4]) for e in ev if e[2]=="con" and e[3]=="vout"]; off=float(_o.environ.get('OFFMS','150'))/1000
ev=[(t+off,v) for t,v in ev]
ks=[(.03,.1),(.1,.3),(.3,1),(1,2),(2,5),(5,10),(10,15),(15,20),(20,25),(25,35),(35,45),(45,60)]
print("  step     "+" ".join(f"{a}-{b}s".rjust(7) for a,b in ks))
v=np.nan_to_num(d[:,1],nan=0.0); dv=np.abs(v[8:]-v[:-8])
st=[]
for t,val in ev:   # the byte count lags the samples by 0.1 to 1.5 s: the step is where OUT+ starts to move
    e=int(t*1000); w=np.where(dv[max(e-600,0):e+3000]>15)[0]
    st.append(max(e-600,0)+int(w[0]) if len(w) else e)
for j,(t,val) in enumerate(ev):
    a=st[j]; b=st[j+1] if j+1<len(ev) else len(d)
    r=[]
    for x0,x1 in ks:
        s=d[a+int(x0*1000):min(a+int(x1*1000),b)]; s=s[np.isfinite(s[:,2])][:,2]
        r.append(f"{np.mean(s):+7.0f}" if len(s)>=(x1-x0)*900 else "      .")
    print(f"{val:>6} V  "+" ".join(r),flush=True)
