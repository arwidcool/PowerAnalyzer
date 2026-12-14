import serial, time, re, statistics as st
ser = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c, w=0.25):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(2048).decode("ascii","replace")
def rd(ch, n=8):
    v = []
    for _ in range(n):
        m = re.search(r"code\s+(-?\d+)\s+(-?[\d.]+) V", cmd(f"adc {ch}"))
        if m: v.append(float(m.group(2)))
    return st.mean(v), (max(v)-min(v)) if v else 0
for state in ("1", "0", "1"):
    cmd(f"k1 {state}", 0.6)
    vals = {ch: rd(ch) for ch in (0, 1, 2)}
    print(f"K1 {'closed' if state=='1' else 'open  '}: " + "  ".join(f"IN{c} {m*1000:8.3f} mV (pp {p*1000:.2f})" for c,(m,p) in vals.items()), flush=True)
