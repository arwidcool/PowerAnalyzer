# RZ13 (after 1st sweep) against RZ14 (after 2nd): rest mean, 0.1 s noise, first 0.1 s; from raw records via tenth
import numpy as np,os,sys
for n in sys.argv[1:]:
    f=f"D:/pio-build/tmp/tx-new-{n}.csv"
    if not os.path.exists(f) or os.path.getsize(f)<1000: os.system(f"D:/pio-build/tmp/tenth-2121.exe D:/pio-build/raw/raw-{n}-1223.bin > {f}")
    a=np.genfromtxt(f,delimiter=","); mv=np.flatnonzero(abs(np.diff(a[:,1]))>.05)+1; mv=mv[np.r_[True,np.diff(mv)>5]]; e=np.r_[mv,len(a)]
    V=[];M=[];S=[];F=[]
    for p,q in zip(e[:-1],e[1:]):
        if q-p>18 and a[p+12,1]>.3:
            r=a[p+10:q-2,2]; V.append(a[p+12,1]); M.append(np.nanmean(r)); S.append(np.nanstd(r)); F.append(np.nanmax(abs(a[p:p+2,2]))/1e3)
    M,S,F=map(np.array,(M,S,F))
    print(n,"V    "," ".join("%4.0f"%x for x in V)); print("  rest nA "," ".join("%4.0f"%x for x in M)); print("  noise nA"," ".join("%4.0f"%x for x in S)); print("  0.1s uA "," ".join("%4.0f"%x for x in F))
    print("  rest median %.0f worst %.0f mean %.0f | noise median %.0f worst %.0f | first 0.1 s median %.1f worst %.1f uA"%(np.median(abs(M)),abs(M).max(),M.mean(),np.median(S),S.max(),np.median(F),F.max()),flush=True)
    os.system(f'grep -E "low line|auto-zero|learned" D:/pio-build/raw/raw-{n}-1223.bin.con.txt')
