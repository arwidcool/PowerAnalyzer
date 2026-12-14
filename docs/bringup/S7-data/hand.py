"""hand.py out.png probe vdiv centre timebase - owner-ordered hand setting of CH1 (2026-12-14), then read and screenshot."""
import socket, sys, time
out, probe, vdiv, centre, tb = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4]), sys.argv[5]
s = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def w(c): s.sendall((c + "\n").encode())
def q(c):
    w(c); d = b""
    while not d.endswith(b"\n"): d += s.recv(4096)
    return d.decode().strip()
for c in (":RUN", ":TRIG:SWE AUTO", ":CHAN1:DISP ON", ":CHAN1:COUP DC", f":CHAN1:PROB {probe}"):
    w(c)
time.sleep(0.5)
w(f":CHAN1:SCAL {vdiv}"); w(f":CHAN1:OFFS {-centre}"); w(f":TIM:SCAL {tb}"); w(f":TRIG:EDGE:LEV {centre}")
time.sleep(1.5)
print("set:", "probe", q(":CHAN1:PROB?"), "V/div", q(":CHAN1:SCAL?"), "offset", q(":CHAN1:OFFS?"))
for k in ("VAVG", "VMAX", "VMIN", "VPP", "FREQ"):
    print(k, q(f":MEAS:ITEM? {k},CHAN1"))
w(":DISP:DATA? PNG"); d = b""
while True:
    d += s.recv(65536)
    if len(d) > 2:
        n = int(d[1:2])
        if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]): break
n = int(d[1:2]); open(out, "wb").write(d[2 + n:2 + n + int(d[2:2 + n])]); print("ok", out)
