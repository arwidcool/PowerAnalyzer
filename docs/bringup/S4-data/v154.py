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
def rd():
    return [q(f":MEAS:ITEM? {k},CHAN1") for k in ("VAVG", "VPP", "FREQ")]
for c in ("en lmr 1", "iset ma 20", "en cos 1", "pump 1", "range high", "vout 15"): cmd(c)
time.sleep(1.5)
for code in ("vout 15.4", "vset raw 64950"):
    cmd(code); time.sleep(1.0); code = code.replace(" ", "_")
    r = subprocess.run([sys.executable, SM, f"{S}/v154_{code}.png", "0.002", "15.4", "x10"], capture_output=True, text=True, timeout=45)
    print(f"code {code} DC:", (r.stdout.strip().splitlines() or [r.stderr.strip()[-120:]])[0], flush=True)
    for rg in ("high", "auto", "low"):
        cmd(f"range {rg}"); time.sleep(1.2)
        a, pp, f = rd()
        print(f"  {rg:5} avg {a:8.4f} V", flush=True)
    cmd("range high")
r = subprocess.run([sys.executable, SM, f"{S}/v154_ac.png", "0.002", "ac", "x10"], capture_output=True, text=True, timeout=45)
print("AC:", (r.stdout.strip().splitlines() or [r.stderr.strip()[-120:]])[0], flush=True)
for rg in ("high", "auto", "low"):
    cmd(f"range {rg}"); time.sleep(1.2)
    a, pp, f = rd()
    fs = f"{f:.0f} Hz" if f < 9e37 else "none"
    print(f"  AC {rg:5} pp {pp*1000:6.1f} mV {fs:>10}", flush=True)
cmd("range high")
