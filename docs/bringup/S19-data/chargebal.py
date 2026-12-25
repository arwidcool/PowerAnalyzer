# charge balance: error charge (app reading, 0 is true) per move, rises against falls, by size and voltage.
# closed loops must return the charge whatever the capacitor does, so rise + fall error is a reading error.
import numpy as np,glob,os
R=[]
for f in sorted(glob.glob("D:/pio-build/tmp/tx-new-*.csv")):
    n=os.path.basename(f)[7:-4]
    if n.startswith("H"): continue
    try: a=np.genfromtxt(f,delimiter=",")
    except Exception as e: print(n,e); continue
    if a.ndim<2 or len(a)<30: continue
    v=a[:,1]; i=np.nan_to_num(a[:,2]); mv=np.flatnonzero(abs(np.diff(v))>.05)+1; mv=mv[np.r_[True,np.diff(mv)>4]]; e=np.r_[mv,len(a)]
    for p,q in zip(e[:-1],e[1:]):
        if q-p<12 or p<4: continue
        v0=v[p-2]; v1=v[p+8]; d=v1-v0
        if min(v0,v1)<.3 or abs(d)<.15: continue
        rest=np.mean(i[p+8:min(q-2,p+20)]) if q-p>12 else 0
        R.append((n,v0,v1,d,(i[p-1:p+8]-rest).sum()*.1/1e3))   # uC
D=np.array([r[1:] for r in R]); print(len(D),"moves")
print("error as capacitance uF (charge/dV): + = reads too much positive current in a rise")
print("size V      Vmid    rises n med  p10 p90 |  falls n med  p10 p90   (uF)")
for lo,hi in((.15,.6),(.6,1.3),(1.3,3),(3,6),(6,15)):
    for a,b in((0,2.5),(2.5,5),(5,8),(8,11),(11,16)):
        m=(D[:,0]+D[:,1])/2; s=(abs(D[:,2])>lo)&(abs(D[:,2])<=hi)&(m>a)&(m<=b); o="%4.1f-%4.1f  %4.1f-%4.1f"%(lo,hi,a,b)
        for g in(1,-1):
            x=D[s&(np.sign(D[:,2])==g)]; c=x[:,3]/x[:,2] if len(x) else []
            o+=" | %3d "%len(x)+("%6.2f %6.2f %6.2f"%(np.median(c),*np.percentile(c,(10,90))) if len(x)>1 else "   -")
        print(o)
