# Stream at 800 kSPS beside other traffic: which one makes it lose samples?   mix.py IP SECONDS
import socket, sys, threading, time
sys.path.insert(0, __file__.replace("\\", "/").rsplit("/", 1)[0] + "/../../../firmware/main-h417/tools")
from pa_stream import Stream
ip, sec = sys.argv[1], float(sys.argv[2])
def line(port):
    s = socket.create_connection((ip, port), 3); s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); return s, s.makefile("rb")
def q(c, *l):
    c[0].sendall(("\n".join(l) + "\n").encode()); return [c[1].readline() for _ in l]
ctl = line(5025); ctl[0].sendall(b"ACQ ON\n"); print(q(ctl, "ACQ?", "SYST:FAUL?"), flush=True)
def run(name, lines, per, console=False):
    stop = threading.Event(); n = [0, 0.0]
    def ask():
        c = line(5025)
        while not stop.is_set():
            t = time.perf_counter(); q(c, *lines); d = time.perf_counter() - t; n[0] += 1; n[1] = max(n[1], d); time.sleep(max(0, per - d))
        c[0].close()
    th = threading.Thread(target=ask) if lines else None
    k = socket.create_connection((ip, 5024), 3) if console else None
    if th: th.start()
    s = socket.create_connection((ip, 5026), 3); st = Stream(); t0 = time.perf_counter(); b = 0
    while time.perf_counter() - t0 < sec: d = s.recv(1 << 16); b += len(d); st.feed(d)
    el = time.perf_counter() - t0; s.close(); stop.set()
    if th: th.join()
    if k: k.close()
    print(f"{name:34} {st.good/el:8.0f} /s  lost {st.lost:8d}  drop {st.drop}  asks {n[0]}, slowest {n[1]*1e3:.1f} ms", flush=True); time.sleep(.3)
if len(sys.argv) > 3:   # only these queries, one run each, 10 a second
    for x in sys.argv[3:]: run(x, x.split(","), .1)
else:
    run("stream alone", None, 0)
    run("+ console port open", None, 0, True)
    run("+ SYST:ERR? 10/s", ["SYST:ERR?"], .1)
    run("+ 8 set queries 10/s", ["VOLT?", "CURR?", "OUTP?", "SENS:CURR:RANG?", "SENS:CURR:RANG:AUTO?", "STAT:OPER:COND?", "STAT:QUES:COND?", "SYST:FAUL?"], .1)
    run("+ MEAS? 10/s", ["MEAS?"], .1)
    run("+ MEAS? nonstop", ["MEAS?"], 0)
    run("stream alone again", None, 0)
print(q(ctl, "SYST:FAUL?"), flush=True); ctl[0].sendall(b"ACQ OFF\n")
