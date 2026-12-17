# How long each network query holds the board's main loop.   looptime.py IP [QUERY...]
import socket, sys, time
ip = sys.argv[1]
Q = sys.argv[2:] or ["*IDN?", "MEAS?", "VOLT?", "CURR?", "OUTP?", "SENS:CURR:RANG?", "SENS:CURR:RANG:AUTO?", "STAT:OPER:COND?", "STAT:QUES:COND?", "SYST:FAUL?", "SYST:ERR?", "BAD:CMD?;:SYST:ERR?", "VOLT 0", "CURR 0.02"]
def opn(port):
    s = socket.create_connection((ip, port), 3); s.settimeout(3); return s
c = opn(5024)
def loop():
    c.sendall(b"loop\r\n"); b = b""
    while b"since the last" not in b: b += c.recv(4096)
    return b.decode().split("longest pass")[1].split(", since")[0].strip()
s = opn(5025); f = s.makefile("rb")
time.sleep(.5); loop(); time.sleep(.5); print(f"{'idle + the loop command':26} {loop()}", flush=True)
for q in Q:
    for _ in range(20):
        s.sendall((q + "\n").encode())
        if "?" in q: f.readline()
        time.sleep(.01)
    print(f"{q:26} {loop()}", flush=True)
