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
def rd():
    vpp, vmax, vmin, f = (q(f":MEAS:ITEM? {k},CHAN1") for k in ("VPP", "VMAX", "VMIN", "FREQ"))
    fs = f"{f:.0f} Hz" if f < 9e37 else "none"
    clip = " CLIPPED" if vmax > 0.039 or vmin < -0.039 else ""
    return f"{vpp*1000:6.1f} mV pp {fs:>10}{clip}", vpp
for rng in ("low", "auto"):
    for v0, v1 in ((10, 9), (15, 13.5)):
        cmd("range high"); cmd(f"vout {v0}"); time.sleep(1.5); cmd(f"range {rng}"); time.sleep(1.5)
        print(f"{rng:4} {v0} V before: {rd()[0]}", flush=True)
        cmd(f"vout {v1}")
        for t in (0.5, 1.0, 2.0):
            time.sleep(t - (0 if t == 0.5 else (0.5 if t == 1.0 else 1.0)))
            s_, vpp = rd()
            print(f"{rng:4} {v0}->{v1} V +{t}s: {s_}", flush=True)
            if vpp > 0.04: shot(f"{S}/step_{rng}_{v0}_{t}.png")
cmd("range high")
