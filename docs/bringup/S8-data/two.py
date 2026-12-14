"""two.py out.png tb ch2_vdiv - owner-ordered two-channel setup (2026-12-14): CH1 HIGH_CMP DC 1 V/div upper half,
CH2 VLDO AC lower half, both 10x, trigger CH1 falling. Reads back every setting, then measures and screenshots."""
import socket, sys, time
out, tb, v2 = sys.argv[1], sys.argv[2], float(sys.argv[3])
s = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def w(c): s.sendall((c + "\n").encode())
def q(c):
    w(c); d = b""
    while not d.endswith(b"\n"): d += s.recv(4096)
    return d.decode().strip()
for c in (":RUN", ":TRIG:SWE AUTO", ":CHAN1:DISP ON", ":CHAN2:DISP ON", ":CHAN1:PROB 10", ":CHAN2:PROB 10",
          ":CHAN1:COUP DC", ":CHAN2:COUP AC", ":CHAN2:BWL 20M"):
    w(c)
time.sleep(0.6)
w(":CHAN1:SCAL 1"); w(":CHAN1:OFFS 0.35")          # 1.65 V sits 2 div above centre
w(f":CHAN2:SCAL {v2}"); w(f":CHAN2:OFFS {-2 * v2}")  # 0 V (AC) sits 2 div below centre
w(f":TIM:SCAL {tb}"); w(":TIM:OFFS 0")
w(":TRIG:EDGE:SOUR CHAN1"); w(":TRIG:EDGE:SLOP NEG"); w(":TRIG:EDGE:LEV 1.65")
for k in ("VMAX", "VMIN", "VPP"):
    w(f":MEAS:ITEM {k},CHAN2")
w(":MEAS:ITEM FREQ,CHAN1")
time.sleep(2.0)
for ch in (1, 2):
    print(f"CH{ch}: probe {q(f':CHAN{ch}:PROB?')}  coup {q(f':CHAN{ch}:COUP?')}  V/div {q(f':CHAN{ch}:SCAL?')}  offset {q(f':CHAN{ch}:OFFS?')}")
print("CH2 VMAX", q(":MEAS:ITEM? VMAX,CHAN2"), "VMIN", q(":MEAS:ITEM? VMIN,CHAN2"), "VPP", q(":MEAS:ITEM? VPP,CHAN2"),
      "| CH1 FREQ", q(":MEAS:ITEM? FREQ,CHAN1"))
w(":DISP:DATA? PNG"); d = b""
while True:
    d += s.recv(65536)
    if len(d) > 2:
        n = int(d[1:2])
        if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]): break
n = int(d[1:2]); open(out, "wb").write(d[2 + n:2 + n + int(d[2:2 + n])]); print("ok", out)
