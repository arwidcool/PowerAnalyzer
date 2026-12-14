import sys, time, re, serial
R = float(sys.argv[1]); vmax = float(sys.argv[2]); step = float(sys.argv[3])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.2):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(4096).decode("ascii","replace")
for c in ("en lmr 1", "iset ma 20", "pump 1", "range auto", "vout 0"): cmd(c, 0.4)
print([l.strip() for l in cmd("en cos 1", 2.5).splitlines() if "PASS" in l or "refused" in l or "FAIL" in l])
print([l.strip() for l in cmd("k1 1", 0.5).splitlines() if "K1" in l or "refused" in l])
cmd("cmp clear")
def lv():
    m = re.search(r"HIGH_CMP (\w+), MID_CMP (\w+): (\w+)", cmd("range", 0.15)); return m.groups() if m else ("?","?","?")
prev = None; n = int(round(vmax/step))
for d, rng in (("up", range(0, n+1)), ("down", range(n, -1, -1))):
    for k in rng:
        v = k*step; cmd(f"vout {v:.3f}", 0.12); g = lv()
        if g[2] != prev:
            print(f"{d:4s} vout {v:6.2f} V  I_load {v/R*1e6:7.1f} uA  HIGH_CMP {g[0]:4s} MID_CMP {g[1]:4s} -> {g[2]}", flush=True)
            prev = g[2]
cmd("vout 5", 0.5)
print("".join(l+"\n" for l in cmd("cmp", 0.6).splitlines()[1:] if l.strip() and l.strip()!=">"))
