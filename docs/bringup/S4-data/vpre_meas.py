import socket, sys, time
s=socket.create_connection(("192.168.0.130",5555),timeout=5)
def w(c): s.sendall((c+"\n").encode())
def q(c): w(c); return s.recv(4096).decode().strip()
if sys.argv[1]=="setup":
    for c in [":CHAN1:DISP 1",":CHAN1:PROB 10",":CHAN1:COUP DC",":CHAN1:SCAL 0.5",":CHAN1:OFFS -5",
              ":TIM:MAIN:SCAL 0.002",":TRIG:EDGE:SOUR CHAN1",":TRIG:EDGE:LEV 5.8",":TRIG:SWE AUTO",":RUN"]: w(c)
    time.sleep(0.5); print("setup ok")
else:
    time.sleep(1.5)
    for m in ("VAVG","VMAX","VMIN","VPP"):
        print(m, q(f":MEAS:ITEM? {m},CHAN1"))
