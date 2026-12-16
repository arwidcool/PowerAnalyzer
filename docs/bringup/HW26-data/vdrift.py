# 5 V code held, Keithley (autozero on) every few seconds.   vdrift.py SECONDS [cold]
import sys,time
src=open(__file__.replace("\\","/").rsplit("/",1)[0]+"/calvolt.py",encoding="utf-8").read(); A=sys.argv[:]; sys.argv=["x","none"]
exec(src.split("ok = False")[0])
if len(A)>2: lab("set","korad_ka3005ps","output","false","--confirmed"); time.sleep(8); lab("set","korad_ka3005ps","output","true","--confirmed"); time.sleep(3); t0=time.time()
else: t0=time.time()
try:
    for c in ("vout 0","k1 0","sense 0","range high","iset ma 100"): cmd(c)
    cmd("en lmr 1",.7,None); cmd("en cos 1",.9,None); cmd("acq start",.5,None); cmd("k1 1",.5,None); cmd("vset raw 21210"); time.sleep(1)
    while time.time()-t0<float(A[1]):
        v=keith(); a=one(cmd("ads",.6,None)); i=a.find("VREF "); print(f"{time.time()-t0:6.1f} s {v*1000:.3f} mV | {a[i:i+16]}",flush=True); time.sleep(5)
finally:
    for c,w in (("vout 0",.5),("k1 0",.3),("acq stop",.3),("en cos 0",.3),("en lmr 0",.3)): cmd(c,w,None)
