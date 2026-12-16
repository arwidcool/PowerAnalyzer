# Repeats chosen set voltages, up and down, with the loop's own reading and the Keithley range.   vmiss.py V V V ...
import sys
src=open(__file__.replace("\\","/").rsplit("/",1)[0]+"/calvolt.py",encoding="utf-8").read(); A=sys.argv[:]; sys.argv=["x","none"]
exec(src.split("ok = False")[0])
try:
    for c in ("vout 0","k1 0","sense 0","range high","iset ma 100"): cmd(c)
    cmd("en lmr 1",.7,None); cmd("en cos 1",.9,None); cmd("acq start",.5,None); cmd("k1 1",.5,None)
    for v in map(float,A[1:]):
        setv(v); time.sleep(4); K=[]
        for _ in range(3): K.append((float(lab("get","keithley_2000","fetch"))-v)*1e3)
        r=one(cmd("sense",.4,None)); m=re.search(r"reads (\S+) V.*trim (\S+) mV.*steps (\d+)",r)
        print(f"{v:7.3f} V: Keithley"," ".join(f"{k:+.3f}" for k in K),"mV | loop",f"{(float(m[1])-v)*1e3:+.3f} mV, trim {m[2]}, steps {m[3]}" if m else r[:160],"| range",lab("get","keithley_2000","range")[-60:],flush=True)
finally:
    for c,w in (("vout 0",.5),("k1 0",.3),("acq stop",.3),("en cos 0",.3),("en lmr 0",.3)): cmd(c,w,None)
