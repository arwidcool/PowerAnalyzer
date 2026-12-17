# SCPI query time over the cable: raw socket and VISA HiSLIP.   ethlat.py IP N
import socket, sys, time, pyvisa
ip, n = sys.argv[1], int(sys.argv[2])
def st(name, f):
    d = []; bad = 0
    for _ in range(n):
        t = time.perf_counter(); r = f(); d.append((time.perf_counter() - t) * 1e3); bad += "," not in r
    d.sort(); print(f"{name}: {n} queries, wrong {bad}, median {d[n//2]:.2f} ms, 99 % {d[int(n*.99)]:.2f}, worst {d[-1]:.2f}", flush=True)
s = socket.create_connection((ip, 5025), 3); s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); f = s.makefile("rb")
def raw(): s.sendall(b"*IDN?\n"); return f.readline().decode()
st("socket", raw); s.close()
v = pyvisa.ResourceManager("@py").open_resource(f"TCPIP::{ip}::hislip0::INSTR"); v.timeout = 3000
st("HiSLIP", lambda: v.query("*IDN?")); v.close()
