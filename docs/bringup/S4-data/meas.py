"""meas.py out.png [scpi ...] - send setup commands, wait, read CH1 measurements, save a screenshot (light glue)."""
import socket, sys, time
s = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def w(c): s.sendall((c + "\n").encode())
def q(c):
    w(c); d = b""
    while not d.endswith(b"\n"):
        d += s.recv(4096)
    return d.decode().strip()
def shot(fn):
    w(":DISP:DATA? PNG"); d = b""
    while True:
        c = s.recv(65536)
        if not c: break
        d += c
        if len(d) > 2:
            n = int(d[1:2])
            if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]): break
    n = int(d[1:2]); open(fn, "wb").write(d[2 + n:2 + n + int(d[2:2 + n])])
for c in sys.argv[2:]: w(c)
time.sleep(2.5)
out = []
for item in ("VMAX", "VMIN", "VPP", "VAVG", "FREQ"):
    try: out.append(f"{item} {q(f':MEAS:ITEM? {item},CHAN1')}")
    except Exception as e: out.append(f"{item} err {e}")
print("  ".join(out))
shot(sys.argv[1]); print("ok", sys.argv[1])
