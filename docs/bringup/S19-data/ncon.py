# ncon.py "cmd" ...: console commands over TCP (the USB console port is gone), full replies
import sys,time,socket
PORT=int(open("D:/pio-build/tmp/z/conport.txt").read())
s=socket.create_connection(("192.168.0.104",PORT),3); s.settimeout(.05)
def rd(w):
    b=b""; t=time.time(); last=time.time()
    while time.time()-t<w:
        try:
            d=s.recv(4096)
            if d: b+=d; last=time.time()
        except socket.timeout:
            if b and time.time()-last>.25: break
    return b.decode("ascii","replace").replace("\r","")
rd(.3)
for c in sys.argv[1:]:
    s.sendall((c+"\r").encode()); print(rd(2.0),flush=True)
