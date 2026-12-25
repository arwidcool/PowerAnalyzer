# zero-table correction by voltage from RZ1..RZ6, scored on records it has not seen. Rest means from 1 s after the move, nA
import numpy as np,os
def stops(n):
    f=f"D:/pio-build/tmp/tx-new-{n}.csv"
    if not os.path.exists(f): os.system(f"D:/pio-build/tmp/tenth-2121.exe D:/pio-build/raw/raw-{n}-1222.bin > {f}")
    a=np.genfromtxt(f,delimiter=","); mv=np.flatnonzero(abs(np.diff(a[:,1]))>.02)+1; mv=mv[np.r_[True,np.diff(mv)>5]]; e=np.r_[mv,len(a)]; R=[]
    for p,q in zip(e[:-1],e[1:]):
        if q-p>18 and a[p+12,1]>.4: y=a[p+10:q-2,2]; R.append((np.nanmean(a[p+12:q-2,1]),np.nanmean(y),np.nanmean(a[p+30:q-2,2]) if q-p>50 else np.nan,np.nanmean(a[p+int(12):p+23,2])))
    return np.array(R)
S={n:stops(n) for n in ["RZ%d"%k for k in range(1,13)]+["REP1","REP2","REP3","REP4","REP5","REP6","MV6","MV7","MV8","MV9","LV7","LV8","RS1","HO1","HO2"]}
tr=np.concatenate([S["RZ%d"%k] for k in range(1,7)]); vs=np.round(tr[:,0]); kn=np.unique(vs); y=np.array([np.mean(tr[vs==k,1]) for k in kn]); print("table V  "," ".join("%4d"%k for k in kn)); print("table nA "," ".join("%4.0f"%k for k in y))
T=[0,0]
for n,s in S.items():
    if len(s)==0: print(n,"no stops"); continue
    c=np.interp(s[:,0],kn,y); d=s[:,1]; o=d-c; tag="fitted on" if n in ["RZ%d"%k for k in range(1,7)] else "unseen"
    print("%-5s %-9s stops %3d | now: mean %4.0f median|x| %3.0f worst %4.0f | with table: mean %4.0f median|x| %3.0f worst %4.0f"%(n,tag,len(s),d.mean(),np.median(abs(d)),abs(d).max(),o.mean(),np.median(abs(o)),abs(o).max()),flush=True)
    if tag=="unseen": T.append((d,o))
D=np.concatenate([x[0] for x in T[2:]]); O=np.concatenate([x[1] for x in T[2:]]); print("ALL unseen %d stops: median %.1f -> %.1f, rms %.1f -> %.1f, worst %.0f -> %.0f | better %d worse %d by over 2 nA"%(len(D),np.median(abs(D)),np.median(abs(O)),D.std() if 0 else np.sqrt((D**2).mean()),np.sqrt((O**2).mean()),abs(D).max(),abs(O).max(),(abs(O)<abs(D)-2).sum(),(abs(O)>abs(D)+2).sum()))
