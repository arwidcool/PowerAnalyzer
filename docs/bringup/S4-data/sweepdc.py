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


import subprocess
SM = "G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/tools/scope_meas.py"
for c in ("en lmr 1", "iset ma 20", "en cos 1", "pump 1", "range high"): cmd(c)
time.sleep(1.0)
for v in (1, 5, 10, 15):
    cmd("range high"); cmd(f"vout {v}"); time.sleep(1.5)
    r = subprocess.run([sys.executable, SM, f"{S}/dc_{v}v_fit.png", "0.002", str(v), "x10"], capture_output=True, text=True, timeout=45)
    print((r.stdout.strip().splitlines() or [r.stderr.strip()[-120:]])[0], flush=True)
    for rg in ("high", "auto", "low"):
        cmd(f"range {rg}"); time.sleep(1.2)
        vpp, vmax, vmin, vavg, f = (q(f":MEAS:ITEM? {k},CHAN1") for k in ("VPP", "VMAX", "VMIN", "VAVG", "FREQ"))
        fs = f"{f:.0f} Hz" if f < 9e37 else "none"
        print(f"{v:>4} V {rg:5} avg {vavg:8.4f} V  pp {vpp*1000:7.1f} mV  {fs:>10}", flush=True)
        if vpp > 0.04: shot(f"{S}/dc_{v}v_{rg}.png")
cmd("range high")
