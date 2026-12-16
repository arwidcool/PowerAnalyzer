# Set voltages with the correction loop against the Keithley.   vloop.py N SEED
import random,sys
src=open(__file__.replace("\\","/").rsplit("/",1)[0]+"/calvolt.py",encoding="utf-8").read(); A=sys.argv[:]; sys.argv=["x","none"]
exec(src.split("ok = False")[0])
T0=time.perf_counter(); random.seed(int(A[2])); V=[.1,.5,1,1.2,1.8,2.5,3.3,3.7,4.2,5,7.5,9,10,11,11.5,12,13.5,15,15.2]+sorted(random.randrange(100,15201)/1000 for _ in range(int(A[1]))); E=[]
try:
    for c in ("vout 0","k1 0","sense 0","range high","iset ma 100"): cmd(c)
    cmd("en lmr 1",.7,None); cmd("en cos 1",.9,None); cmd("acq start",.5,None); cmd("k1 1",.5,None); setv(5); time.sleep(5)
    for v in V:
        setv(v); time.sleep(2); k=keith(); E.append(((k-v)*1e3,v)); print(f"{time.perf_counter()-T0:5.0f} s {v:7.3f} V set: {k:.6f} V  {E[-1][0]:+.3f} mV",flush=True)
    for n,q in (("up to 11.8 V",[e for e in E if e[1]<=11.8]),("above 11.8 V",[e for e in E if e[1]>11.8])): print(n,len(q),"points, lowest",min(q),"highest",max(q),"below:",sum(e<0 for e,v in q),flush=True)
finally:
    for c,w in (("faults",.3),("vout 0",.5),("k1 0",.3),("acq stop",.3),("en cos 0",.3),("en lmr 0",.3)): r=one(cmd(c,w,None)); print(r[:120] if c=="faults" else "",end="",flush=True)
    print()
