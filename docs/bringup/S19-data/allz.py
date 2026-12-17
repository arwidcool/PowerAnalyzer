import serial,socket,time
s=serial.Serial("COM17",921600,timeout=.02)
def c(x,w=.3):
    s.reset_input_buffer(); s.write((x+"\r").encode()); time.sleep(w); return s.read(8000).decode("utf-8","replace")
k=socket.create_connection(("192.168.0.104",5025),3); k.setsockopt(6,1,1); f=k.makefile("rb")
def m(n=30):
    a=0
    for _ in range(n): k.sendall(b"MEAS?\n"); a+=float(f.readline().split(b",")[1])*1e6
    return a/n
try:
    print("output stage off, low %.3f uA"%m(),flush=True)
    c("vout 0");c("k1 0");c("iset ma 100");c("en lmr 1",.3);c("en cos 1",.6)
    print("   V      low uA   mid uA   high mA",flush=True)
    for v in(0,.5,1,2,3,3.28,3.3,4,5,7,10,12,15,5,1,0):
        c("range low",.1);c(f"vout {v}",3); l=m(); c("range mid",.2); d=m(); c("range high",.2); h=m()
        print(f"{v:5} {l:9.3f} {d:8.2f} {h/1e3:8.3f}",flush=True)
finally:
    for x in("vout 0","range auto","en cos 0","en lmr 0","iset ma 0"): c(x,.3)
    print(" ".join(c("faults").split())[:110])
