# segres.py resid.csv: mean residual of each 1 s window by time in dwell, |mean| averaged over dwells (nA)
import sys,numpy as np
d=np.genfromtxt(sys.argv[1],delimiter=",",skip_header=1,usecols=(4,5,6))
r,s,u=d[:,0],d[:,1],d[:,2]
bins=[(1,2),(2,3),(3,6),(6,10),(10,20),(20,30),(30,47)]
out={b:[] for b in bins}
for sg in np.unique(s):
    idx=np.where(s==sg)[0]; t=np.arange(len(idx))/1000.0
    for b in bins:
        for t0 in np.arange(b[0],b[1],1.0):
            m=(t>=t0)&(t<t0+1)&(u[idx]==1)
            if m.sum()>500: out[b].append(r[idx][m].mean())
print(" ".join(f"{b[0]}-{b[1]}s {np.mean(np.abs(out[b])) if out[b] else float('nan'):5.1f} (max {np.max(np.abs(out[b])) if out[b] else float('nan'):5.0f})" for b in bins))
