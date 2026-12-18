# cmp2.py <capA.bin> <capB.bin>: the same step sequence captured twice: raw mean per window after each step (every 1 ms bin),
# second minus first, nA. No model: this is how far the board's own draw repeats.
import sys,os,numpy as np
def load(b):
    d=np.genfromtxt(b+".fit.csv",delimiter=",",skip_header=1,usecols=(1,2,4),filling_values=np.nan)
    ev=[l.split() for l in open(b+".ev")]; bpm=os.path.getsize(b)/(len(d)+1900)
    ev=[(int(e[1])/bpm,e[4]) for e in ev if e[2]=="con" and e[3]=="vout"]
    v=np.nan_to_num(d[:,0]); dv=np.abs(v[8:]-v[:-8]); st=[]
    for t,val in ev:
        e=int(t)+150; w=np.where(dv[max(e-600,0):e+3000]>15)[0]; st.append(max(e-600,0)+int(w[0]) if len(w) else e)
    return d,ev,st+[len(d)]
A,B=load(sys.argv[1]),load(sys.argv[2])
ks=[(1,2),(2,5),(5,10),(10,15),(15,20),(20,25)]
print("   step  | first: "+" ".join(f"{a}-{b}s".rjust(8) for a,b in ks)+" | second minus first: "+" ".join(f"{a}-{b}s".rjust(7) for a,b in ks))
for j in range(1,len(A[1])):
    r=[[],[]]
    for q,(d,ev,st) in enumerate((A,B)):
        a,e=st[j],st[j+1]-100
        for x0,x1 in ks:
            s=d[a+x0*1000:min(a+x1*1000,e)]; s=s[(s[:,1]==0)&np.isfinite(s[:,2]),2]
            r[q].append(np.mean(s) if len(s)>=(x1-x0)*900 else np.nan)
    print(f"{A[1][j][1]:>6} V | "+" ".join(f"{x:8.0f}" if np.isfinite(x) else "       ." for x in r[0])+" | "+" ".join(f"{y-x:+7.0f}" if np.isfinite(x) and np.isfinite(y) else "      ." for x,y in zip(*r)),flush=True)
