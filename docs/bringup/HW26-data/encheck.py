# HW-26: LDO switch-on 10 times, full replies. K1 open.
import re, time, serial
s = serial.Serial("COM17", 921600, timeout=0.005)
def cmd(c, w):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w: b += s.read(4096)
    return " ".join(b.decode("utf-8", "replace").split())
cmd("clear", .1); cmd("vout 0", .1); cmd("range auto", .1); cmd("iset ma 100", .1)
for k in range(10):
    a = cmd("en lmr 1", .3); b = cmd("en cos 1", .5); ok = "LDO on" in b
    print(f"## {k}: {'on' if ok else 'NOT ON'} | {a[:110] if not ok else ''} | {b[:330] if not ok else b[9:100]}", flush=True)
    cmd("en cos 0", .1); cmd("en lmr 0", .3 if k % 2 else .05); cmd("clear", .05)
print("##", cmd("faults", .2)[:200])
