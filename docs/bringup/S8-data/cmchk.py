"""cmchk.py R_ohm - pot on the posts, range forced LOW (hold none): IN1 (2 ohm amp, feeds HIGH_CMP) and IN0 (200 ohm amp)
16-read means at 1..9 V against I = V/R. Shows whether the 2 ohm amp's output moves with output voltage. Output off at end."""
import re, sys, time, serial
R = float(sys.argv[1])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.12):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def mean(ch, n=16):
    v = [float(m.group(1)) for _ in range(n) if (m := re.search(rf"IN{ch} \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd(f"adc {ch}")))]
    return sum(v) / len(v) if v else float("nan")
cmd("iset ma 20", 0.3); cmd("range low", 0.3); cmd("vout 1", 0.5); cmd("k1 1", 1.0)
try:
    for v in (1, 3, 5, 7, 9):
        cmd(f"vout {v}", 0.6)
        i = v / R * 1e3; a1 = mean(1); a0 = mean(0)
        print(f"{v} V  I {i:6.4f} mA  IN1 {a1*1e3:7.2f} mV  (IN1 - 40 mV/mA x I) {a1*1e3 - 40*i:6.2f} mV  IN0 {a0:6.4f} V  IN0/I {a0/i*1e3:6.0f} ohm", flush=True)
finally:
    cmd("vout 0", 0.5); cmd("k1 0", 0.5); cmd("range auto", 0.3); print("output off, range auto", flush=True)
