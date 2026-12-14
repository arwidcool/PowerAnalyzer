import socket, sys, time
s=socket.create_connection(("192.168.0.130",5555),timeout=5)
def w(c): s.sendall((c+"\n").encode())
def shot(fn):
    w(":DISP:DATA? PNG"); d=b""
    while True:
        try: c=s.recv(65536)
        except Exception: break
        if not c: break
        d+=c
        if len(d)>2:
            n=int(d[1:2])
            if len(d)>=2+n and len(d)>=2+n+int(d[2:2+n]): break
    n=int(d[1:2]); open(fn,"wb").write(d[2+n:2+n+int(d[2:2+n])])
for c in sys.argv[2:]: w(c)
time.sleep(2.0)
shot(sys.argv[1]); print("ok", sys.argv[1])
