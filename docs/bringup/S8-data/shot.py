"""shot.py out.png - read-only: trigger state, CH2 settings, and a screenshot of what the scope holds now."""
import socket, sys
s = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def q(c):
    s.sendall((c + "\n").encode()); d = b""
    while not d.endswith(b"\n"): d += s.recv(4096)
    return d.decode().strip()
print("trig", q(":TRIG:STAT?"), "| tb", q(":TIM:SCAL?"), "| CH2", q(":CHAN2:SCAL?"), q(":CHAN2:OFFS?"), q(":CHAN2:COUP?"))
s.sendall(b":DISP:DATA? PNG\n"); d = b""
while True:
    d += s.recv(65536)
    if len(d) > 2:
        n = int(d[1:2])
        if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]): break
n = int(d[1:2]); open(sys.argv[1], "wb").write(d[2 + n:2 + n + int(d[2:2 + n])]); print("ok")
