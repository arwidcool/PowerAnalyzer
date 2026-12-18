# nlib.py: console over TCP 5024 (one connection) + SCPI 5025, for the zero work without the USB console
import socket,time
class Con:
    def __init__(s): s.s=socket.create_connection(("192.168.0.104",5024),3); s.s.settimeout(.05); s.rd(.3)
    def rd(s,w):
        b=b""; t=time.time(); last=t
        while time.time()-t<w:
            try:
                d=s.s.recv(4096)
                if d: b+=d; last=time.time()
            except socket.timeout:
                if b and time.time()-last>.15: break
        return b.decode("ascii","replace").replace("\r","")
    def __call__(s,c,w=1.0): s.s.sendall((c+"\r").encode()); return " ".join(s.rd(w).split())
class Scpi:
    def __init__(s): s.s=socket.create_connection(("192.168.0.104",5025),3); s.s.settimeout(4); s.f=s.s.makefile("rb")
    def q(s,x): s.s.sendall((x+"\n").encode()); return s.f.readline().decode().strip()
    def w(s,x): s.s.sendall((x+"\n").encode()); time.sleep(.2)
