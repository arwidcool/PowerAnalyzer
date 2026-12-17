# capacitor model into the EEPROM: capload.py nF0 .. nF9 C10nF   (from cleansim3.py: 6 straight, 4 with play; the last one the capacitor in 10 nF)
import binascii,serial,struct,sys,time
T=[int(x) for x in sys.argv[1:]]; assert len(T)==11
p=serial.Serial("COM17",921600,timeout=.02)
def con(x,w=1.,until="\n>"):
    p.reset_input_buffer(); p.write((x+"\r").encode()); t=time.time(); b=b""
    while time.time()-t<w and until.encode() not in b: b+=p.read(500)
    return b.decode("utf-8","replace")
for k,v in enumerate(T):
    r=con(f"cal cap {k} {v}")
    if f"cap {k} = {v}" not in r: raise SystemExit(f"value {k} not taken: {r!r}")
r=con("cal cap on"); want="%08X"%binascii.crc32(struct.pack("<11h",*T)); print(r.strip(),"want",want)
if want not in r or "cap on" not in r: raise SystemExit("CRC wrong, not saved")
print(con("cal save",5,"cap saved")+con("",.3)); print(con("cal show"))
