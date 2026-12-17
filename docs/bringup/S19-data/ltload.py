# fast ADC table from a vcal3.py run: ltload.py FILE  -> cal lt 0..63, on, save. Reads the CRC back.
import binascii,re,serial,struct,sys,time
P=[(float(m[2])+float(m[3])/1e3,-float(m[3])*1e3) for m in re.finditer(r"set +([\d.]+)  Keithley +([\d.]+) .*fast-K ([+-][\d.]+)",open(sys.argv[1]).read())]
d={}
for x,y in P: d.setdefault(round(x,1),[]).append((x,y))
P=sorted((sum(a for a,_ in v)/len(v),sum(b for _,b in v)/len(v)) for v in d.values())
def at(x):
    if x<=P[0][0]: return P[0][1]
    for (x0,y0),(x1,y1) in zip(P,P[1:]):
        if x<=x1: return y0+(y1-y0)*(x-x0)/(x1-x0)
    return P[-1][1]
T=[round(at(k*.262144)) for k in range(64)]
p=serial.Serial("COM17",921600,timeout=.02)
def con(x,w=1.,until="\n>"):
    p.reset_input_buffer(); p.write((x+"\r").encode()); t=time.time(); b=b""
    while time.time()-t<w and until.encode() not in b: b+=p.read(500)
    return b.decode("utf-8","replace")
for k,v in enumerate(T):
    r=con(f"cal lt {k} {v}")
    if f"lt {k} = {v}" not in r: raise SystemExit(f"point {k} not taken: {r!r}")
r=con("cal lt on"); want="%08X"%binascii.crc32(struct.pack("<64h",*T)); print(T); print(r.strip(),"want",want)
if want not in r or "lt on" not in r: raise SystemExit("CRC wrong, not saved")
print(con("cal save",4,"lt saved")+con("",.3)); print(con("cal show"))
