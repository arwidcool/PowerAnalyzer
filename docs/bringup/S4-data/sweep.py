"""sweep.py - VLDO ripple at 1/5/10/15 V in high, auto, low. Scope stays as scope_meas.py left it (AC, x1, 10 mV/div).
Reads VPP/FREQ per point, screenshot only when VPP is over 40 mV. Light glue."""
import socket, sys, time
import serial

S = sys.argv[1]
sc = socket.create_connection(("192.168.0.130", 5555), timeout=5)


def q(c):
    sc.sendall((c + "\n").encode())
    d = b""
    while not d.endswith(b"\n"):
        d += sc.recv(4096)
    return float(d.decode().strip())


def shot(fn):
    sc.sendall(b":DISP:DATA? PNG\n")
    d = b""
    while True:
        d += sc.recv(65536)
        if len(d) > 2:
            n = int(d[1:2])
            if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]):
                break
    n = int(d[1:2])
    open(fn, "wb").write(d[2 + n:2 + n + int(d[2:2 + n])])


ser = serial.Serial("COM17", 115200, timeout=0.05)


def cmd(c):
    ser.reset_input_buffer()
    ser.write((c + "\r").encode())
    buf, t0 = b"", time.time()
    while time.time() - t0 < 1.0:
        buf += ser.read(512)
        if buf.rstrip().endswith(b">") and len(buf) > len(c) + 2:
            break


sc.sendall(b":TRIG:EDGE:LEV 0\n")
print(f"{'V':>4} {'range':6} {'VPP mV':>7} {'VMAX':>6} {'VMIN':>6} {'FREQ':>10}")
for v in (1, 5, 10, 15):
    cmd("range high")
    cmd(f"vout {v}")
    time.sleep(2.0)
    for r in ("high", "auto", "low"):
        cmd(f"range {r}")
        time.sleep(1.2)
        vpp, vmax, vmin, f = (q(f":MEAS:ITEM? {k},CHAN1") for k in ("VPP", "VMAX", "VMIN", "FREQ"))
        fs = f"{f:.0f} Hz" if f < 9e37 else "none"
        clip = "  CLIPPED?" if vmax > 0.039 or vmin < -0.039 else ""
        print(f"{v:>4} {r:6} {vpp * 1000:7.1f} {vmax * 1000:6.1f} {vmin * 1000:6.1f} {fs:>10}{clip}", flush=True)
        if vpp > 0.04:
            shot(f"{S}/sw_{v}v_{r}.png")
cmd("range high")
