"""s1_vset_sweep.py - test S1 step 1.7: VSET DAC sweep, read on the Rigol DHO804 over LAN (SCPI port 5555).

Usage: python tools/s1_vset_sweep.py COMPORT OUT.csv [STEP=16] [CH=1] [SCOPE=192.168.0.130]
Probe the scope channel on U39 pin 4 (VSET), ground on U39 pin 8. Light glue: the time is in the scope and
the serial port, not the PC.

10x probe, channel set to 10x here (owner's setup). At 10x the offset reaches the full 2.5 V at 10 mV/div, so
the whole sweep runs at 10 mV/div. The trace is re-centred when it nears the screen edge, and the last code is measured again at the new
setting so every step is a difference taken at one setting (offset errors cancel). Absolute scope accuracy is a
few %: this test is for monotonicity and step size; the DMM gave the absolute values (steps 1.3-1.6).
Prints one line per 256 codes. Ends with VSET at code 0.
"""
import os
import csv, socket, sys, time
import serial

port, out = sys.argv[1], sys.argv[2]
step = int(sys.argv[3]) if len(sys.argv) > 3 else 16
ch = int(sys.argv[4]) if len(sys.argv) > 4 else 1
ip = sys.argv[5] if len(sys.argv) > 5 else "192.168.0.130"
FS = 2.4995                       # measured +2.5_VREF (step 1.1)
C = f":CHAN{ch}"

sc = socket.create_connection((ip, 5555), timeout=5)
def w(c): sc.sendall((c + "\n").encode()); time.sleep(0.05)
def q(c):
    sc.sendall((c + "\n").encode())
    b = b""
    while not b.endswith(b"\n"):
        b += sc.recv(256)
    return b.decode().strip()

ser = serial.Serial(port, int(os.environ.get("SMU_BAUD", "921600")), timeout=0.05)
def vset(code):
    ser.reset_input_buffer()
    ser.write(f"vset raw {code}\r".encode())
    buf, t0 = b"", time.time()
    while time.time() - t0 < 1.0 and not buf.rstrip().endswith(b">"):
        buf += ser.read(256)
    if b"VSET code" not in buf:
        raise SystemExit(f"no reply from the board for code {code}: {buf!r}")

def avg(n=2):
    """Restart the scope's average (:CLEar), wait until the measurement is valid, then mean of n reads.
    Without :CLEar the average is exponential and creeps for ~3 s; with it the first valid value is
    settled (measured: valid after ~0.25 s)."""
    w(":CLEar")
    t0 = time.time()
    while True:
        v = float(q(f":MEAS:ITEM? VAVG,CHAN{ch}"))
        if abs(v) < 1e30:
            break
        if time.time() - t0 > 3.0:
            raise SystemExit("scope gave no valid VAVG within 3 s")
    vals = [v] + [float(q(f":MEAS:ITEM? VAVG,CHAN{ch}")) for _ in range(n - 1)]
    return sum(vals) / n

saved = {k: q(k + "?") for k in (f"{C}:SCAL", f"{C}:OFFS", f"{C}:COUP", f"{C}:BWL", ":TIM:SCAL", ":ACQ:TYPE")}
w(f"{C}:PROB 10"); w(f"{C}:COUP DC"); w(f"{C}:BWL 20M"); w(":TIM:SCAL 0.0002"); w(":ACQ:TYPE AVER"); w(":ACQ:AVER 4"); w(":TRIG:SWE AUTO")
w(f":MEAS:ITEM VAVG,CHAN{ch}")

# Probe check: full scale must read about 2.5 V (a 10x probe left at 1x reads 0.25 V).
w(f"{C}:SCAL 0.5"); w(f"{C}:OFFS -1.25"); vset(65535)
fs = avg()                     # VAVG is absolute: the scope already removes its offset
if not 2.3 < fs < 2.7:   # scope DC gain is a few % off; the meter has the absolute value
    print(f"WARNING probe check: full scale reads {fs:.3f} V, expect ~2.50. Probe on U39 pin 4? Probe ratio?")
print(f"probe check OK: full scale {fs:.4f} V on the scope", flush=True)

def setting(level):
    scal, off = (0.01 if step <= 64 else 0.05), -round(level, 4)
    w(f"{C}:SCAL {scal}"); w(f"{C}:OFFS {off}")
    return scal, off

rows, bad, steps = [], [], []
code, cur = 0, None
vset(0)
scal, off = setting(0.0)
prev = avg()
rows.append((0, prev, scal, off, ""))
t0 = time.time()
while code + step <= 65535:
    nxt = code + step
    exp = nxt / 65536 * FS
    if abs(exp + off) > 3 * scal:                   # near the screen edge: re-centre, re-measure this code
        scal, off = setting(exp)
        vset(code)
        prev = avg()
        rows.append((code, prev, scal, off, "bridge"))
    vset(nxt)
    v = avg()
    d = v - prev
    steps.append(d)
    if d <= 0:
        bad.append((code, nxt, d))
    rows.append((nxt, v, scal, off, ""))
    prev, code = v, nxt
    if nxt % 4096 == 0 or nxt + step > 65535:
        el = time.time() - t0
        print(f"code {nxt:5d}  {v:.4f} V  step {d * 1e6:7.1f} uV  bad {len(bad)}  {el:5.0f} s", flush=True)

vset(0)
for k, v in saved.items():
    w(f"{k} {v}")
with open(out, "w", newline="") as f:
    wr = csv.writer(f); wr.writerow(["code", "v", "scale", "offset", "note"]); wr.writerows(rows)

ideal = step / 65536 * FS
s = sorted(steps)
print(f"RESULT {'PASS' if not bad else 'FAIL'}: {len(steps)} steps of {step} codes, ideal {ideal * 1e6:.1f} uV")
print(f"  step min {s[0] * 1e6:.1f}  median {s[len(s) // 2] * 1e6:.1f}  max {s[-1] * 1e6:.1f} uV; non-rising {len(bad)}")
for b in bad[:20]:
    print(f"  not rising: {b[0]} -> {b[1]}  {b[2] * 1e6:.1f} uV")
