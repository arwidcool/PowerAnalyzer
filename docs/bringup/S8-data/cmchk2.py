"""cmchk2.py - K1 OPEN (no external load), range forced LOW: IN1 (2 ohm amp) and IN0 (200 ohm amp) 32-read mean and
spread at 1..9 V and back 9..1 V. Any change with voltage here is not the pot or V/R math. Output off at the end."""
import re, statistics as st, time, serial
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.12):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def reads(ch, n=32):
    return [float(m.group(1)) for _ in range(n) if (m := re.search(rf"IN{ch} \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd(f"adc {ch}")))]
cmd("k1 0", 0.5); cmd("iset ma 20", 0.3); cmd("range low", 0.3)
print(cmd("k1", 0.3).strip().splitlines()[1], flush=True)
try:
    for v in (1, 3, 4, 5, 7, 9, 7, 5, 4, 3, 1):
        cmd(f"vout {v}", 0.8)
        a1 = reads(1); a0 = reads(0)
        print(f"{v} V  IN1 mean {st.mean(a1)*1e3:6.2f} mV sd {st.stdev(a1)*1e3:4.2f} (n {len(a1)})   "
              f"IN0 mean {st.mean(a0)*1e3:7.2f} mV sd {st.stdev(a0)*1e3:5.2f}", flush=True)
finally:
    cmd("vout 0", 0.5); cmd("range auto", 0.3); print("output off (K1 open), range auto", flush=True)
