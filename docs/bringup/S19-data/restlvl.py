# twelve identical runs: mean at rest (1 s after the move to the end of the stop) stop by stop, nA
import numpy as np,os,re
M=[];lab=None;P=None
for n in range(1,13):
    f=f"D:/pio-build/tmp/tx-new-RZ{n}.csv"
    if not os.path.exists(f): os.system(f"D:/pio-build/tmp/tenth-2121.exe D:/pio-build/raw/raw-RZ{n}-1222.bin > {f}")
    a=np.genfromtxt(f,delimiter=","); mv=np.flatnonzero(abs(np.diff(a[:,1]))>.05)+1; mv=mv[np.r_[True,np.diff(mv)>5]]; e=np.r_[mv,len(a)]; R=[]
    for p,q in zip(e[:-1],e[1:]):
        if q-p>18 and a[p+12,1]>.3: R.append((round(a[p+12,1]),np.nanmean(a[p+10:q-2,2])))
    c=open(f"D:/pio-build/raw/raw-RZ{n}-1222.bin.con.txt",errors="replace").read(); z=re.search(r"auto-zero: low (-?\d+)",c); l=re.search(r"live low (-?\d+).*?learned (-?\d+)",c); w=re.search(r"low line (-?\d+) nA at 7 V, (-?\d+)",c)
    t=os.path.getmtime(f"D:/pio-build/raw/raw-RZ{n}-1222.bin"); M.append([x[1] for x in R]); s=[x[0] for x in R]
    if n==1: print("stops V                                  "," ".join("%4d"%x for x in s))
    print("RZ%-2d gap %4.0f s az %s live/learned %s line %s"%(n,t-P if P else 0,z and z[1],l and l.groups(),w and w.groups()),"|"," ".join("%4.0f"%x for x in M[-1]),"| mean %.0f"%np.mean(M[-1]),flush=True); P=t
k=min(map(len,M)); M=np.array([m[:k] for m in M]); r=M.mean(1); q=M-r[:,None]; st=q.mean(0)
print("rms: all %.1f | level of each run %.1f | pattern shared by all runs %.1f | rest %.1f nA"%(np.sqrt((M**2).mean()),np.sqrt((r**2).mean()),np.sqrt((st**2).mean()),(q-st).std())); print("shared pattern"," ".join("%.0f"%x for x in st))
