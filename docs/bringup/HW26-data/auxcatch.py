# HW-26 26.16: catch a wrong supply (IN4) sample next to a DAC write. K1 open, 5 <-> 5.3 V steps, 'adc 4' and 'log 2048' in the same burst.
import re, time
exec(open(__file__.replace("\\","/").replace("HW26-data/auxcatch.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def burst(t,wait):
    s.reset_input_buffer(); s.write(t.encode()); t0=time.time(); b=b""
    while time.time()-t0<wait:
        b+=s.read(8192)
        if b"log end" in b: break
    return b.decode("ascii","replace")
raw=open(__file__.replace(".py","_raw.txt"),"w",encoding="utf-8")
try:
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range low",0.5); cmd("acq start",1.2); cmd("vout 5",1.0)
    for k in range(24):
        v=5.3 if k%2==0 else 5.0
        t=burst(f"vout {v}\radc 4\rlog 2048\r",4.0); raw.write(f"=== {k} vout {v}\n{t}\n"); raw.flush()
        r=[(int(i),int(c),int(x),st) for i,c,x,st in re.findall(r"^\s+(\d+)\s+[\d.]+ us\s+IN(\d)\s+(\d+)\s+[\d.]+ V\s+(\S+)",t,re.M)]
        a=re.search(r"IN4 PSU_VMON.*",t); aux=[(i,x,st) for i,c,x,st in r if c==4]
        nd=sum(st=="drop" for *_,st in r); bad=[q for q in aux if q[1]<40000]
        badv=[(i,c,x) for i,c,x,st in r if c==3 and st!="drop" and not 19500<x<22000]
        bad0=[(i,c,x) for i,c,x,st in r if c==0 and st not in("drop","blank") and not 7000<x<11500]
        print(f"{k} v{v}: n {len(r)} drops {nd} aux {aux} | adc4 {a.group(0)[-20:].strip() if a else 'none'} | bad IN3 {badv[:4]} bad IN0 {bad0[:4]}",flush=True)
        for i,x,st in bad: print("   around:",[q for q in r if i-12<=q[0]<=i+6],flush=True)
        if "SUPPLY DROP" in t: print("   SUPPLY DROP",flush=True); break
    cmd("acq stop",0.6)
finally:
    cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); cmd("faults",0.4)
