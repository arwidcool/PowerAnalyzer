import sys,numpy as np,os,re
sys.path.insert(0,r"G:\Other computers\Main PC\Sebbe Module\SMU\PowerAnalyzer\docs\bringup\S19-data")
n=sys.argv[1]; EXT=float(sys.argv[2]) if len(sys.argv)>2 else 0
d=np.genfromtxt("D:/pio-build/jfit/sw-%s.csv"%n,delimiter=",")
t=open("D:/pio-build/raw/raw-%s.bin.con.txt"%n,errors="replace").read(); q=re.findall(r"low line (-?\d+) nA at 7 V, (-?\d+) nA/V x 10, with auto-zero (-?\d+)",t)[-1]; A,B,Z=map(int,q); d[:,4]-=Z+A+B/10*(d[:,1]-7)
L=[]
T0=os.path.getmtime("D:/pio-build/raw/raw-%s.bin.ev"%n)
with open("D:/pio-build/tmp/spool/readings.log",errors="replace") as h:
    h.seek(0,2); h.seek(max(0,h.tell()-int(6e6))); h.readline()
    for l in h:
        p=l.split()
        try: L.append([float(x) for x in p[:3]])
        except ValueError: pass
L=np.array([x for x in L if len(x)==3]); L=L[(L[:,0]>T0-600)&(L[:,0]<T0+5)]; print(len(L),L[:1],L[-1:])
best=(9e9,0); g=d[np.isfinite(d[:,4])]
for t0 in np.arange(T0-310,T0-220,.1):
    k=(L[:,0]>t0+36)&(L[:,0]<t0+200); 
    if k.sum()<50: continue
    e=np.median(abs(np.interp(L[k,0]-t0,d[:,0],d[:,1])-L[k,1]))+np.mean(np.minimum(1,abs(np.interp(L[k,0]-t0,d[:,0],d[:,1])-L[k,1])))
    if e<best[0]: best=(e,t0)
print("aligned",best); t0=best[1]; o=[]
for s in np.unique(d[:,3]):
    k=d[(d[:,3]==s)&(d[:,2]>=2)&np.isfinite(d[:,4])]
    if len(k)<15 or k[0,0]<36: continue
    m=(L[:,0]-t0>=k[0,0])&(L[:,0]-t0<=k[-1,0]-.2)
    if m.sum()>2: o.append((k[:,1].mean(),k[:,4].mean(),L[m,2].mean()))
o=np.array(o); sc=1e9 if abs(o[:,2]).max()<1e-3 else 1; o[:,2]*=sc
print("V, replay, board, board-replay"); print("  ".join("%.2f:%+.0f/%+.0f/%+.0f"%(a,b,c,c-b) for a,b,c in o))
