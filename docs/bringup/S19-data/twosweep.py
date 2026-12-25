# resting offset after the sweep inside a run: with the new line (as shown), the old line, the mean of both
import numpy as np,os
A={0:[],1:[],.5:[]}; seen=("REP4","REP5","REP6","FS3","FS6","FS7","FS8")
H={x.split()[0]:int(x.split()[4]) for x in open("D:/pio-build/tmp/hc2.txt")}; BAD=set(k[4:-4]+"\n" for k in H if H[k]<=190)
for l in open("D:/pio-build/tmp/sweeps.txt"):
    w=l.split()
    if len(w)!=6: continue
    n=w[0][4:-4]; p="D:/pio-build/tmp/parts-%s.npy"%(n[:-5] if n.endswith("-1223") else n)
    if not os.path.exists(p): continue
    o,os_,nw,ns=map(float,w[1:5]); a=np.load(p); t=(a[:,0]-a[0,0])%(2**32/8e5); g=(a[:,4]>.9)&(a[:,3]>-2e9); a=a[g]; t=t[g]
    if n+'\n' in BAD or (o==0 and os_==0): continue
    # moment the line changed: from the console times
    c=[x.split(" ",1) for x in open("D:/pio-build/raw/"+w[0]+".con.txt",errors="replace") if x[:2]=="17"]; T=[float(x[0]) for x in c if "zero sweep: done" in x[1]][0]-float(c[0][0])+3
    k=(t*10).astype(int); m=np.bincount(k); v,r,cc=[np.where(m>20,np.bincount(k,a[:,j])/np.maximum(m,1),np.nan) for j in(1,2,3)]; i=np.array([i for i in range(10,len(v)) if i/10>T and v[i]>.3 and not np.isnan(v[i-10:i+1]).any() and abs(v[i-10:i+1]-v[i]).max()<.02])
    if len(i)<20: continue
    S=np.array([(v[q].mean(),(r+cc)[q].mean()) for q in np.split(i,np.flatnonzero((np.diff(i)>3)|(abs(np.diff(v[i]))>.05))+1) if len(q)>=8]); S=S[abs(S[:,1])<1000]
    if len(S)<5: continue
    out=[]
    for f in A:
        e=S[:,1]+f*((nw-o)+(ns-os_)/10*(S[:,0]-7)); out.append("%5.1f %6.1f"%(np.median(abs(e)),abs(e).max()))
        if n[:-5] not in seen: A[f]+=list(e)
    print("%-11s stops %2d lines %4.0f -> %4.0f | |offset| median, worst: new %s | old %s | mean %s%s"%(n,len(S),o,nw,*out,"  (idea came from it)" if n[:-5] in seen else ""),flush=True)
for f,nm in((0,"new"),(1,"old"),(.5,"mean")): e=np.abs(A[f]); print("unseen runs, %-4s: %d stops, median %.1f, 90%% %.1f, worst %.1f, rms %.1f nA"%((nm,len(e),np.median(e),np.quantile(e,.9),e.max(),np.sqrt((e**2).mean())) if len(e) else (nm,0,0,0,0,0)))
