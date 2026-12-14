import serial, time, re, statistics as st
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.08):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); t0=time.time(); b=b""
    while time.time()-t0 < 0.6:
        b += ser.read(256)
        if b"code" in b and b.rstrip().endswith(b">"): break
    return b.decode("ascii","replace")
def rd(n=40):
    v = []
    for _ in range(n):
        m = re.search(r"IN0 \S+\s+code\s+(-?\d+)\s+(-?[\d.]+) V", cmd("adc 0"))
        if m: v.append(float(m.group(2)))
    return st.mean(v), st.stdev(v)/len(v)**0.5, len(v)
PED, TZ = 0.0500786, 4000.0
res = {}
for state in ("1", "0", "1", "0"):
    cmd(f"k1 {state}"); time.sleep(0.6)
    m, se, n = rd()
    res.setdefault(state, []).append(m)
    print(f"K1 {'closed' if state=='1' else 'open  '}: IN0 {m*1000:8.3f} mV +-{se*1000:.2f} (n {n})  = {(m-PED)/TZ*1e6:6.2f} uA over the pedestal", flush=True)
d = st.mean(res["1"]) - st.mean(res["0"])
print(f"1 Mohm current = {d*1000:.2f} mV / 4000 V/A = {d/TZ*1e6:.2f} uA")
cmd("k1 1")
