# zldump.py out.txt: the board's LOW zero-load table + fine, "mV nA" per point, for rawdec
import serial,time,re,sys
sp=serial.Serial("COM17",921600,timeout=.2); sp.reset_input_buffer(); sp.write(b"cal show zl\r"); time.sleep(1.5)
r=sp.read(20000).decode("utf-8","replace")
rows=re.findall(r"\n +\d+ +(\d+)\.(\d+) +(-?\d+) +-?\d+ +-?\d+ +(-?\d+)",r)
az=re.search(r"auto-zero: low (-?\d+) nA",r)
with open(sys.argv[1],"w") as f:
    for a,b,lo,fi in rows: f.write(f"{int(a)*1000+int(b)} {int(lo)+int(fi)}\n")
print(len(rows),"points; auto-zero low",az[1] if az else "?")
