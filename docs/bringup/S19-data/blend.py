# zero line: this sweep alone, or blended with the ones before it (same power-on), on each run's stops from 3 s
import re,numpy as np
import subprocess,sys
S={}
for f in ("ol3.txt","ol3lv.txt"):
    for l in open("D:/pio-build/tmp/"+f):
        m=re.match(r"(\w+)-1222 sweep ([+-]\d+) nA ([+-][\d.]+) nA/V",l)
        if m: S[m[1]]=(float(m[2]),float(m[3]))
r=np.load("D:/pio-build/tmp/resid385.npy"); idx=lambda n: int("".join(c for c in (n+"-1222")[:5] if c.isdigit()))+(100 if n[0]=="R" else 0)
G=[["N03","N04","N05","N06"],["N08","N09"],["N10","N11","N12"],["N13","N14","N15","LV3","LV4","LV5","LV6","REP1","REP2","REP3"]]
print("sweeps:"," ".join("%s %+.0f/%+.1f"%(n,*S[n]) for g in G for n in g if n in S))
def run(gain,only=None):
    out=[];per=[]
    for g in G:
        c=None;k=0
        for n in g:
            if n not in S: continue
            s=np.array(S[n]); k+=1; c=s if c is None else c+max(1/k,gain)*(s-c)
            if n[0]=="L": continue
            q=r[(r[:,0]==idx(n))&(r[:,1]>.3)]; y=q[:,2]+(s[0]-c[0])+(s[1]-c[1])*(q[:,1]-7); per.append((n,np.median(abs(y)))); 
            if only is None or (k>1)==only: out+=list(y)
    x=abs(np.array(out)); return len(x),np.median(x),np.sqrt((x**2).mean()),np.quantile(x,.9),x.max(),per
for gain in (1,.7,.5,.35,.25,.15):
    a=run(gain); b=run(gain,True); print("weight of the new sweep %.2f: all n %d median %.1f rms %.1f 90 %% %.1f worst %.1f | runs with one before: n %d median %.1f rms %.1f 90 %% %.1f | "%(gain,*a[:5],*b[:4])+" ".join("%s %.0f"%p for p in a[5]))
print("\nper run, sweep alone -> weight 0.35: median, 90 %, worst")
def per(gain):
    o={}
    for g in G:
        c=None;k=0
        for n in g:
            if n not in S: continue
            s=np.array(S[n]); k+=1; c=s if c is None else c+max(1/k,gain)*(s-c)
            if n[0]=="L": continue
            q=r[(r[:,0]==idx(n))&(r[:,1]>.3)]; y=abs(q[:,2]+(s[0]-c[0])+(s[1]-c[1])*(q[:,1]-7)); o[n]=(k,np.median(y),np.quantile(y,.9),y.max(),np.sqrt((y**2).mean()))
    return o
a=per(1);b=per(.35); W=[0,0]
for n in a:
    if a[n][0]>1: print(n," ".join("%5.1f->%5.1f"%(a[n][i],b[n][i]) for i in (1,2,3,4))); W[int(b[n][4]<a[n][4])]+=1
print("runs better / worse by rms:",W[1],W[0])
