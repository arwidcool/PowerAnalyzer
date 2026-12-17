# measpoll.py out.txt seconds: MEAS? on a second SCPI link, time-stamped, as rawcap runs
import socket,time,sys
o=open(sys.argv[1],"w"); T=float(sys.argv[2])
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
t0=time.time()
while time.time()-t0<T:
    sc.sendall(b"MEAS?\n"); v=fs.readline().decode().strip(); o.write(f"{time.time():.3f} {v}\n"); o.flush()
