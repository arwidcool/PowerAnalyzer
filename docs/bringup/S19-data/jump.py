import serial,socket,time
s=serial.Serial("COM17",921600,timeout=.02)
def c(x,w=.3):
    s.reset_input_buffer(); s.write((x+"\r").encode()); time.sleep(w); return " ".join(s.read(8000).decode("utf-8","replace").split())
k=socket.create_connection(("192.168.0.104",5025),3); k.setsockopt(6,1,1); f=k.makefile("rb")
def m(n=30):
    a=0
    for _ in range(n): k.sendall(b"MEAS?\n"); a+=float(f.readline().split(b",")[1])*1e6
    return a/n
def both():
    c("range low",.8); l=m(); c("range mid",.15); d=m(); return f"low {l:7.3f}  mid {d:8.3f} uA"
def on(): c("en lmr 1",.3); c("en cos 1",.6)
try:
    c("vout 0");c("k1 0");c("iset ma 100");on()
    for i in range(3): print("nothing changed   ",both(),flush=True)
    for i in range(6): c("acq stop",.1);c("acq start",.2); print("sampling restarted",both(),flush=True)
    for i in range(4): c("en cos 0",.2);c("en cos 1",.6); print("LDO off and on    ",both(),flush=True)
finally:
    for x in("vout 0","range auto","en cos 0","en lmr 0","iset ma 0"): c(x,.3)
    print(c("faults")[:110])
