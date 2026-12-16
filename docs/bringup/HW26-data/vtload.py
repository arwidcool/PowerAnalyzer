# Loads the voltage table, calibrates LDO_VOLT and the two ADS channels, saves.   vtload.py TABLE.txt
import struct,sys,zlib
src=open(__file__.replace("\\","/").rsplit("/",1)[0]+"/calvolt.py",encoding="utf-8").read(); T=[int(x) for x in open(sys.argv[1])]; sys.argv=["x","none"]
exec(src.split("ok = False")[0])
assert len(T)==251
def sure(c,want):
    for k in range(8):
        s.write(b"\r"); time.sleep(.01); s.write((c+"\r").encode()); t=time.perf_counter(); b=b""
        while time.perf_counter()-t<.12 and want.encode() not in b:
            b+=s.read(4096)
            if .03<time.perf_counter()-t<.032: s.write(b"\r")
        if want.encode() in b: return
    raise SystemExit(f"{c}: {b}")
sure("cal set vg 0","vt "); sure("cal set vo -12000","vset +0 ppm  -12000")
for k,v in enumerate(T): sure(f"cal vt {k} {v}",f"vt {k} = {v}\r")
crc=zlib.crc32(struct.pack("<251h",*T)); sure("cal vt on",f"vt on crc {crc:08X}"); print(f"table in, crc {crc:08X}",flush=True)
try:
    for c in ("vout 0","k1 0","sense 0","range high","iset ma 100"): cmd(c)
    cmd("en lmr 1",.7,None); cmd("en cos 1",.9,None); cmd("acq start",.5,None); cmd("k1 1",.5,None)
    for w in ("ldo","ads0","ads1"):
        for n,v in ((1,1),(2,14)):
            setv(v); time.sleep(.5); k=keith(); r=one(cmd(f"cal step {w} {n}",4,"uV")); time.sleep(.1); r+=one(s.read(400).decode("utf-8","replace"))
            if "raw" not in r: raise SystemExit("no capture: "+r)
            print(f"{w} {n}: Keithley {k:.6f}",r[-60:],"|",one(cmd(f"cal dmm {k:.6f}"))[-50:],flush=True)
    sure("cal set date 20261216","vt on")
finally:
    for c,w in (("vout 0",.5),("k1 0",.3),("acq stop",.3),("en cos 0",.3),("en lmr 0",.3)): cmd(c,w,None)
print(one(cmd("cal save",1.5,"vt saved")),flush=True); time.sleep(.2); print(one(cmd("cal show",.5,None)),flush=True)
