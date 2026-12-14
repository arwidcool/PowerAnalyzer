import time, re, statistics as st, serial
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.15):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(4096).decode("ascii","replace")
cmd("range mid", 0.3)
for v in (3.0, 3.10, 3.14, 3.18, 3.22, 3.26, 3.30, 3.40):
    cmd(f"vout {v}", 0.6)
    x = [float(m.group(1)) for _ in range(30) if (m := re.search(r"IN1 \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd("adc 1", 0.08)))]
    print(f"{v:.2f} V  IN1 {st.mean(x)*1000:7.3f} mV  sd {st.stdev(x)*1000:.3f}  load {v/9070*1e6:5.1f} uA", flush=True)
cmd("vout 3.0", 0.5); cmd("range auto")
