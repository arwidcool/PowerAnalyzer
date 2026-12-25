# zput.py curve.txt backup.txt [write] : LOW's zero curve (mV nA, firmware nA) into the board's table: nodes, fine values and the arch of every segment.
# Four points round 3.29 V go, the freed room is used where the curve bends most. The old table is saved to backup.txt first. Without 'write': a dry run.
# The curve comes from raw records, OUT+ without its calibration. The board looks up its zero after it: cal ldo -685 ppm, -71 uV at the pin (26.360).
import serial,time,re,sys,numpy as np
import os
NM=os.path.basename(sys.argv[1])   # zcb-*: already in the unit's calibrated volts. zcr-*: raw volts of the records, converted here. Converted twice on 12-22 15:34 (26.375)
if not NM.startswith(('zcb-','zcr-')): sys.exit('REFUSED: name the curve zcb-* (calibrated volts) or zcr-* (raw volts)')
sp=serial.Serial("COM17",921600,timeout=.05); sp.reset_input_buffer()
def cmd(c,t=.25,quiet=.12):
    sp.write((c+"\r").encode()); o=b""; e=time.time()+t; l=time.time()
    while time.time()<e+3:
        b=sp.read(4096)
        if b: o+=b; l=time.time()
        elif time.time()>e and time.time()-l>quiet: break
    return o.decode("utf-8","replace")
def table():
    r=cmd("cal show zl",1.2,.3); q=re.findall(r"\n +\d+ +(\d+)\.(\d+) +(-?\d+) +-?\d+ +-?\d+ +(-?\d+)",r); return np.array([[int(a)*1000+int(b),int(lo)+int(f)] for a,b,lo,f in q],float),r
cmd('');T,txt=table(); za=cmd("cal za",1); open(sys.argv[2],"w").write(txt+"\n"+za); print(len(T),"points saved to",sys.argv[2]); print(' '.join('%d'%v for v in T[:,0]))
C=np.loadtxt(sys.argv[1])
if not NM.startswith('zcb-'): C[:,0]=np.maximum(0,C[:,0]*(1-685e-6)-.461)
KEEP=lambda v:3240<v<3380
C=np.r_[[[0,T[0,1]]],C,[[15300,C[-1,1]+np.polyfit(C[-4:,0],C[-4:,1],1)[0]*(15300-C[-1,0])]]]   # 0 V stays, the end follows the slope
def want(v): return np.interp(v,C[:,0],C[:,1])
# MID and HIGH share the points: one may go only if a straight line leaves them within 300 nA and 20 uA
MH=np.array([[int(a)*1000+int(b),int(m),int(h)] for a,b,m,h in re.findall(r"\n +\d+ +(\d+)\.(\d+) +-?\d+ +(-?\d+) +(-?\d+)",txt)],float); assert len(MH)==len(T)
def spare(a,b):
    q=MH[(MH[:,0]>a)&(MH[:,0]<b)]; e=lambda c:np.abs(q[:,c]-np.interp(q[:,0],[a,b],[np.interp(a,MH[:,0],MH[:,c]),np.interp(b,MH[:,0],MH[:,c])])).max() if len(q) else 0
    return e(1)<300 and e(2)<20000
DEL=[v for v in (3283,3286,3290,3310) if v in T[:,0]]
ax=[v for v in T[:,0] if v not in DEL]
u=lambda t:4*t*(1-t)
def seg(a,b):
    x=np.arange(a+5,b,5.0)
    if len(x)<2 or KEEP(a) or KEEP(b): return 0,0,0
    t=(x-a)/(b-a); r=want(x)-(want(a)+(want(b)-want(a))*t); G=np.c_[u(t),u(t)*(1-2*t)]; c,*_=np.linalg.lstsq(G,r,rcond=None); c=np.round(np.clip(c,-508,508)/4)*4; e=r-G@c; return c[0],c[1],np.abs(e).max()
# more points nobody needs: where the curve is as good without
while True:
    n=len(ax); worst=max(range(n-1),key=lambda k:seg(ax[k],ax[k+1])[2]); 
    if n>=len(T):
        k=min(range(1,n-1),key=lambda k:seg(ax[k-1],ax[k+1])[2] if not any(KEEP(ax[j]) for j in (k-1,k,k+1)) and spare(ax[k-1],ax[k+1]) else 1e9)
        if seg(ax[k-1],ax[k+1])[2]>=.5*seg(ax[worst],ax[worst+1])[2]: break
        DEL.append(ax.pop(k)) if ax[k] in T[:,0] else ax.pop(k); continue
    a,b=ax[worst],ax[worst+1]; m=min((v for v in np.arange(np.ceil((a+10)/10)*10,b-9,10)),key=lambda v:max(seg(a,v)[2],seg(v,b)[2]),default=None)
    if m is None: break
    ax.insert(worst+1,m)
ax=np.array(ax); INS=[v for v in ax if v not in T[:,0]]; DEL=[v for v in T[:,0] if v not in ax]
e=[seg(a,b)[2] for a,b in zip(ax,ax[1:])]; print('out',DEL,'in',INS); print('what the table leaves of the curve: worst %.0f nA, median %.0f'%(max(e),np.median(e)))
# inside 3.24 to 3.38 V the fit has no say: the board's own values, moved with their neighbours
old=np.interp(ax,T[:,0],T[:,1]); lo,hi=[v for v in ax if v<=3240][-1],[v for v in ax if v>=3380][0]; dl,dh=want(lo)-np.interp(lo,T[:,0],T[:,1]),want(hi)-np.interp(hi,T[:,0],T[:,1])
val=np.array([want(v) if not KEEP(v) else o+(dl if v<3297 else dh) for v,o in zip(ax,old)]); print('change per point:',' '.join('%d:%+d'%(v,b-a) for v,a,b in zip(ax,old,val)))
if len(sys.argv)<4: sys.exit()
for v in DEL: print(cmd("cal zldel %d"%v).strip()[-60:])
for v in INS: print(cmd("cal zlins %d"%v).strip()[-70:])
N,_=table(); assert len(N)==len(ax) and (N[:,0]==ax).all(),"axis differs"
for k in range(len(ax)):
    d=int(round(val[k]-N[k,1]))
    if d: assert "nA at" in cmd("cal zf %d %d"%(k,d),.08,.05),k
for k,(a,b) in enumerate(zip(ax,ax[1:])):
    s,w,_=seg(a,b); r=cmd("cal za %d %d %d"%(k,s,w),.08,.05); assert "bad" not in r,(k,r)
N,_=table(); print('table against the curve, worst node %.1f nA'%np.abs(N[:,1]-val).max()); print(cmd("cal save",1.5).strip()[-120:])
