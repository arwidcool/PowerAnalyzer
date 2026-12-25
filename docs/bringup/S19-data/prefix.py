# prefix.py NAME.. (in time order): put the start-up sweeps, which the unit logs as 0 V, back into the 30 min histories (pre-NAME.csv)
import sys,os,re,numpy as np
R="D:/pio-build/raw/raw-%s.bin"; done=[]
def t0(n):   # start of the record on the PC clock: first .con line is written at once
    return float(open(R%n+".con.txt",errors="replace").readline().split()[0])
def ms(n): return np.genfromtxt(R%n+".ms.csv",delimiter=",",skip_header=1,usecols=1)/1000.
SW=None
for n in sys.argv[1:]:
    p="D:/pio-build/capnl2/pre-%s.csv"%n; b=p+".log0"
    if not os.path.exists(b): os.replace(p,b)
    h=np.loadtxt(b); T=t0(n)
    for m,tm,v in done:
        k=int(round((T-tm)*10)); s=np.nan_to_num(v[:33000]).reshape(-1,100).mean(1); i=len(h)-k
        if 0<=i<len(h): e=min(len(h),i+len(s)); h[i:e]=np.maximum(h[i:e],s[:e-i]); print(n,"sweep of",m,"put in at -%.0f s"%(k/10))
    v=ms(n); SW=v if SW is None and np.nanmax(v[:33000])>5 else SW
    done.append((n,T,v)); np.savetxt(p,h,fmt="%.4f")
# sweeps outside any record: logged end times (sweeprep-1222.txt) and the one N01 started in
import time
E=[time.mktime(time.strptime("2026-12-22 "+x,"%Y-%m-%d %H:%M:%S")) for x in "13:51:16 13:51:46 13:52:16 13:53:04 13:53:47 13:54:36 13:55:21 13:56:06".split()]
if SW is not None:
    w=np.nan_to_num(SW[:33000]).reshape(-1,100).mean(1); a=int(np.argmax(w>.9)); w=w[a:a+280]
    for n,T,v in done:
        p="D:/pio-build/capnl2/pre-%s.csv"%n; h=np.loadtxt(p); c=0
        for e in E+([done[0][1]+1.3] if done[0][0].startswith("N01") else []):
            i=len(h)+int(round((e-28-T)*10)); 
            if i<0 or i>=len(h): continue
            z=min(len(h),i+280); h[i:z]=np.maximum(h[i:z],w[:z-i]); c+=1
        np.savetxt(p,h,fmt="%.4f"); print(n,c,"logged sweeps put in")
