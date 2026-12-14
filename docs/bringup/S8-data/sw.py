import sys, time, serial
a, b, us, wait = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w)
    return [l.strip() for l in ser.read(16384).decode("ascii","replace").replace("\r","").splitlines()[1:] if l.strip() and l.strip() != ">"]
if sys.argv[5:] == ["up"]:
    for c in ("en lmr 1", "iset ma 20", "pump 1", "range auto", "vout 0"): cmd(c, 0.4)
    print(cmd("en cos 1", 2.5)[-1:]); print(cmd("k1 1", 0.5))
    cmd(f"vout {a}", 1.0)
time.sleep(1.0); cmd("cmp clear")
print(cmd(f"sweep {a} {b} {us}"), flush=True)
t0 = time.time(); out = []
while time.time() - t0 < wait:
    time.sleep(1.0); out += cmd("cmp", 0.6)
    if any("sweep done" in l or "aborted" in l for l in out): break
out += cmd("cmp", 0.6)
for l in out: print(l)
