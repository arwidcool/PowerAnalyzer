# zjump.py backup.txt [write] : the bias jump's upper point from 3.295/3.300 V to 3.285 V in the board's zero table (HW-26 26.322). NOT saved: check with a sweep, then 'cal zero ref' + 'cal save'.
# MID and HIGH of the new point are measured afterwards ('cal zl mid|high <k>' with OUT+ on it); until then they are a straight line.
import serial,time,re,sys,os
W={3250:16486,3280:16844,3285:62372,3300:62427,3320:62497,3350:62609,3400:62806}
sp=serial.Serial("COM17",921600,timeout=.05); sp.reset_input_buffer()
def cmd(c,t=.25,q=.12):
    sp.write((c+"\r").encode()); o=b""; e=time.time()+t; l=time.time()
    while time.time()<e+3:
        b=sp.read(4096)
        if b: o+=b; l=time.time()
        elif time.time()>e and time.time()-l>q: break
    return o.decode("utf-8","replace")
def table():
    r=cmd("cal show zl",1.2,.3); return [(int(a)*1000+int(b),int(lo)+int(f),int(m),int(h)) for a,b,lo,m,h,f in re.findall(r"\n +\d+ +(\d+)\.(\d+) +(-?\d+) +(-?\d+) +(-?\d+) +(-?\d+)",r)],r
def arches(t): return {int(v):(int(s),int(w)) for v,s,w in re.findall(r"za \[\d+\] (\d+) mV: sag (-?\d+), skew (-?\d+)",t)}
def zf(k,d):
    r=cmd("cal zf %d %d"%(k,d),.1,.06); assert "nA at" in r,r
cmd(""); T,txt=table(); za=cmd("cal za",1.5,.3); A=arches(za); print("points",len(T),"arches",len(A)); assert len(T)==55 and len(A)>25 and "za on" in za
assert not os.path.exists(sys.argv[1]),"backup exists"; open(sys.argv[1],"w").write(txt+"\n"+za)
O={v:x for v,*x in T}; assert 3295 in O and 3285 not in O and 3280 in O and 3300 in O
if len(sys.argv)<3: sys.exit("dry run")
ax=[v for v,*_ in T]; print(cmd("cal zldel 3295").strip()[-70:])
k=ax.index(3280); zf(k,30000); print(cmd("cal zlins 3285").strip()[-90:]); zf(k,-30000)
T,_=table(); ax=[v for v,*_ in T]; assert len(T)==55 and 3285 in ax,ax
for v,w in W.items():
    i=ax.index(v)
    for _ in range(4):      # one step holds 16 bits only
        d=w-T[i][1]
        if d: zf(i,max(-15000,min(15000,d))); T[i]=(v,T[i][1]+max(-15000,min(15000,d)),*T[i][2:])
for v,(s,w) in A.items():
    if v in (3280,3295): continue
    r=cmd("cal za %d %d %d"%(ax.index(v),s,w),.08,.05); assert "bad" not in r,(v,r)
N,_=table(); B=arches(cmd("cal za",1.5,.3)); print("left",{v:n-W[v] for v,n,*_ in N if v in W})
print("others changed",[(v,n) for v,n,m,h in N if v in O and v not in W and [n,m,h]!=O[v]],"arches the same",B=={v:a for v,a in A.items() if v not in (3280,3295)})
print("3285:",[x for x in N if x[0]==3285])
