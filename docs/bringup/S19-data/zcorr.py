# zcorr.py out-corr.txt "header text" ztab-x.txt [ztab-y.txt ...]: fine table correction from ztab.py runs (relay open, learning off,
# learned zero 0: the reading T is the table error). Point 1 feeds the idle zero (0.154 of it reaches every reading):
# d1 = T1 / 0.846, d_k = T_k + 0.154 d1. Points 0 and 15 to 22 are never written. Several readings of a point: their mean.
# Output: "k d" lines for zfapply2.py (cal zf k d adds d nA). Nothing is sent to the board here.
import sys,re
T={}
for f in sys.argv[3:]:
    for l in open(f):
        m=re.match(r"^k\s+(\d+)\s+(\d+) mV: T\s+([+-]?\d+\.\d+) nA",l)
        if m: T.setdefault(int(m.group(1)),[]).append(float(m.group(3)))
T={k:sum(v)/len(v) for k,v in T.items()}
d1=T[1]/0.846 if 1 in T else 0.0
o=open(sys.argv[1],"w"); o.write("# "+sys.argv[2]+"\n")
if 1 not in T: o.write("# point 1 not measured: d1 = 0\n")
for k in sorted(T):
    if k==0 or 15<=k<=22: continue
    d=d1 if k==1 else T[k]+0.154*d1
    print(f"k {k:2}  T {T[k]:+8.1f}  d {round(d):+5d}",flush=True)
    if round(d)!=0: o.write(f"{k} {round(d)}\n")
o.close()
