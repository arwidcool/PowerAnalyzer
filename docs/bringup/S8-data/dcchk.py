"""dcchk.py - setup check, CH2 ONLY (CH1 off): DC 10x 2 V/div, screen -2..14 V, AUTO.
Prints probe/coupling read back and VAVG/VMAX/VMIN, saves dcchk.png. Compare with the Keithley."""
import socket, time
SC = "C:/Users/CIA/AppData/Local/Temp/claude/9f86ede73636c5f1/1cc4ab75-e707-4fb5-8e28-0cc2cc8c84c0/scratchpad/"
s = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def w(c): s.sendall((c + "\n").encode())
def q(c):
    w(c); d = b""
    while not d.endswith(b"\n"): d += s.recv(65536)
    return d.decode().strip()
def block():
    d = b""
    while True:
        d += s.recv(65536)
        if len(d) > 2:
            n = int(d[1:2])
            if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]): break
    n = int(d[1:2]); return d[2 + n:2 + n + int(d[2:2 + n])]
for c in (":RUN", ":TRIG:SWE AUTO", ":CHAN1:DISP OFF", ":CHAN2:DISP ON", ":CHAN2:PROB 10", ":CHAN2:COUP DC", ":CHAN2:BWL 20M"):
    w(c)
time.sleep(0.4)
w(":CHAN2:SCAL 2"); w(":CHAN2:OFFS -6"); w(":TIM:SCAL 0.001"); w(":TIM:OFFS 0"); w(":TRIG:EDGE:SOUR CHAN2")
for k in ("VAVG", "VMAX", "VMIN"): w(f":MEAS:ITEM {k},CHAN2")
time.sleep(2.0)
print(f"CH2: probe {q(':CHAN2:PROB?')} coup {q(':CHAN2:COUP?')} V/div {q(':CHAN2:SCAL?')} offset {q(':CHAN2:OFFS?')}  "
      f"VAVG {q(':MEAS:ITEM? VAVG,CHAN2')}  VMAX {q(':MEAS:ITEM? VMAX,CHAN2')}  VMIN {q(':MEAS:ITEM? VMIN,CHAN2')}", flush=True)
w(":DISP:DATA? PNG"); open(SC + "dcchk.png", "wb").write(block()); print("saved dcchk.png")
