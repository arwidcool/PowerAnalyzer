"""pickup.py - CH2 only, tip shorted to its ground clip at the posts: AC 10x 20 mV/div, BWL 20M, 500 us/div,
same as the 8.5 captures. Prints VPP/VRMS, saves pickup.png."""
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
for c in (":CHAN1:DISP OFF", ":CHAN2:DISP ON", ":CHAN2:PROB 10", ":CHAN2:COUP AC", ":CHAN2:BWL 20M", ":TRIG:SWE AUTO",
          ":TRIG:COUP DC", ":TRIG:EDGE:SOUR CHAN2"):
    w(c)
time.sleep(0.3)
w(":CHAN2:SCAL 0.02"); w(":CHAN2:OFFS 0"); w(":TIM:SCAL 5e-4"); w(":TIM:OFFS 0")
w(":MEAS:ITEM VPP,CHAN2"); w(":MEAS:ITEM VRMS,CHAN2"); w(":RUN")
for i in range(3):
    time.sleep(1.0)
    print(f"read {i+1}: VPP {float(q(':MEAS:ITEM? VPP,CHAN2'))*1000:.1f} mV  VRMS {float(q(':MEAS:ITEM? VRMS,CHAN2'))*1000:.2f} mV", flush=True)
w(":STOP"); w(":DISP:DATA? PNG"); open(SC + "pickup.png", "wb").write(block()); w(":RUN"); print("saved pickup.png", flush=True)
