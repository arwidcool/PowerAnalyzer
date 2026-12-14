"""relb.py - S8 hold release test B: 9.07 k on the posts, 3.22 V until the Mid hold engages, then vout 0.5 V
(~55 uA, DUT asleep). Streams the low/mid hold state; ends at 3.0 V."""
import sys, time, serial
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def state():
    r = [l.strip() for l in cmd("range", 0.25).splitlines() if "pump" in l]
    h = [l.strip() for l in cmd("hold", 0.25).splitlines() if "low/mid" in l]
    held = "HELD MID" if r and "held mid" in r[0] else "auto"
    return f"{held}  {r[0].split('|')[-2].strip() if r else '?'} || {h[0] if h else '?'}"
if "closed" not in cmd("k1"): print("K1 not closed, stop"); sys.exit()
cmd("iset ma 20"); cmd("range auto"); s = ""
for mv in range(3000, 3601, 20):
    cmd(f"vout {mv/1000:.3f}", 0.3); cmd("cmp clear", 0.2); time.sleep(0.8)
    e = [l for l in cmd("cmp", 0.3).splitlines() if "edges" in l]
    s = state(); print(f"{mv/1000:.2f} V  {e[0].strip() if e else '?'}  || {s}", flush=True)
    if "HELD MID" in s: break
if "HELD MID" not in s: print("mid hold never engaged, stop"); cmd("vout 0", 0.5); cmd("k1 0"); sys.exit()
cmd("vout 0.5", 0.05); t1 = time.time(); print("vout 0.5 V (sleep, ~55 uA)", flush=True)
while time.time() - t1 < 3:
    print(f"0.5 V  {time.time()-t1:4.1f} s  {state()}", flush=True)
print("\n".join(cmd("hold").strip().splitlines()[1:3]), flush=True)
print("faults:", cmd("faults").strip().splitlines()[1:2], flush=True)
cmd("vout 0", 0.5); cmd("k1 0"); print("output off", flush=True)
