# plaw.py <cap.bin>: per long dwell, raw 1 s means (every 1 ms bin) from 2 s after the step fitted with L + A / t^n (grid on n, least squares L and A). Light glue.
import sys,os,numpy as np
b=sys.argv[1]
d=np.genfromtxt(b+".fit.csv",delimiter=",",skip_header=1,usecols=(1,2,4),filling_values=np.nan)
ev=[l.split() for l in open(b+".ev")]; bpm=os.path.getsize(b)/(len(d)+1900)
ev=[(int(e[1])/bpm,float(e[4])) for e in ev if e[2]=="con" and e[3]=="vout"]
v=np.nan_to_num(d[:,0]); dv=np.abs(v[8:]-v[:-8]); st=[]
for t,val in ev:
    e=int(t)+150; w=np.where(dv[max(e-600,0):e+3000]>15)[0]; st.append(max(e-600,0)+int(w[0]) if len(w) else e)
st.append(len(d)); prev=ev[0][1]
print("step        n     A_nA_s^n  per_volt   level_nA   rms_1s_nA  left at 20 s / 60 s / 200 s (nA)")
for j in range(1,len(ev)):
    a,e=st[j],st[j+1]-200; dV=ev[j][1]-ev[j-1][1]
    if e-a<30000: continue
    ts=np.arange(2,(e-a)//1000); y=np.array([np.nanmean(d[a+t*1000:a+t*1000+1000,2]) for t in ts]); tm=ts+0.5
    best=None
    for n in np.arange(0.5,2.01,0.05):
        X=np.vstack([np.ones_like(tm),tm**-n]).T; c,_,_,_=np.linalg.lstsq(X,y,rcond=None); r=np.sqrt(np.mean((y-X@c)**2))
        if best is None or r<best[0]: best=(r,n,c)
    r,n,c=best
    print(f"{ev[j-1][1]:4g}>{ev[j][1]:4g} V {n:4.2f} {c[1]:10.0f} {c[1]/dV:9.0f} {c[0]:10.0f} {r:8.1f}     {c[1]*20**-n:+6.0f} {c[1]*60**-n:+6.0f} {c[1]*200**-n:+6.0f}",flush=True)
