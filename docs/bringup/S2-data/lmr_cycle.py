import serial, time, re, sys
s = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c, hold):
    s.write((c + "\r").encode()); t0 = time.time(); buf = b""
    while time.time() - t0 < hold:
        buf += s.read(256)
    return buf.decode(errors="replace")
for i in range(1, 11):
    on = cmd("en lmr 1", 5.0); off = cmd("en lmr 0", 5.0)
    pu = re.search(r"PG_LMR HIGH, (\d+) ms", on); pd = re.search(r"PG_LMR LOW, (\d+) ms", off)
    print(f"cycle {i:2d}: PG up {pu.group(1) + ' ms' if pu else 'NONE'}, PG down {pd.group(1) + ' ms' if pd else 'NONE'}", flush=True)
print(cmd("en lmr", 0.5).strip().splitlines()[-2] if True else "", flush=True)
