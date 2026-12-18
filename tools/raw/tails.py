# tails.py <cap.bin> : raw mean per window after each step (every 1 ms bin), nA, minus the mean of the last 5 s of the dwell
import sys,os,numpy as np
b=sys.argv[1]
d=np.genfromtxt(b+".fit.csv",delimiter=",",skip_header=1,usecols=(1,2,4),filling_values=np.nan)
ev=[l.split() for l in open(b+".ev")]; bpm=os.path.getsize(b)/ (len(d)+1900)
ev=[(int(e[1])/bpm,e[4]) for e in ev if e[2]=="con" and e[3]=="vout"]
v=np.nan_to_num(d[:,0]); dv=np.abs(v[8:]-v[:-8]); st=[]
for t,val in ev:
    e=int(t)+150; w=np.where(dv[max(e-600,0):e+3000]>15)[0]; st.append(max(e-600,0)+int(w[0]) if len(w) else e)
ks=[(1,2),(2,3),(3,5),(5,7),(7,10),(10,15),(15,20),(20,25),(25,30),(30,35),(35,40),(40,45),(45,50),(50,55),(55,60)]
print("   step  last5s_nA  | "+" ".join(f"{a}-{b_}".rjust(6) for a,b_ in ks))
for j,(t,val) in enumerate(ev):
    a=st[j]; e=st[j+1]-100 if j+1<len(ev) else len(d)
    if e-a<4000: continue
    x=d[a:e]; ok=(x[:,1]==0)&np.isfinite(x[:,2]); ref=np.mean(x[-5000:,2][ok[-5000:]])
    r=[]
    for x0,x1 in ks:
        s=x[x0*1000:min(x1*1000,len(x)-0)]; m=ok[x0*1000:x1*1000]
        r.append(f"{np.mean(s[m[:len(s)],2])-ref:+6.0f}" if len(s)>=(x1-x0)*990 else "     .")
    print(f"{val:>6} V {ref:9.0f}  | "+" ".join(r),flush=True)
