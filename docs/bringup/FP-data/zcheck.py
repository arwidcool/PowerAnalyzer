# New H417 (12-21): zero with nothing on the posts, K1 closed, 1-10 V, shown current by SCPI and raw terms by console. No Keithley.
import serial, socket, time, re
s = serial.Serial("COM17", 921600, timeout=0.05)
def cmd(c, wait=0.6):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.time(); b = b""
    while time.time() - t < wait: b += s.read(4096)
    return b.decode("ascii", "replace").replace("\r", "").strip()
k = socket.create_connection(("192.168.0.106", 5025), timeout=3)
def q(c):
    k.sendall((c + "\n").encode()); b = b""
    while not b.endswith(b"\n"): b += k.recv(4096)
    return b.decode().strip()
try:
    print("faults:", cmd("faults", 0.5).split("counts")[0].replace("\n", " "), flush=True)
    print("acq:", [l for l in cmd("acq stats", 1.0).split("\n") if "IN3" in l or "pauses" in l], flush=True)
    for c in ("vout 0", "en lmr 1", "iset ma 100", "range auto", "en cos 1", "k1 1"): cmd(c, 1.2)
    for v in (1, 3, 5, 10, 5, 1):
        cmd(f"vout {v}", 0.5); t0 = time.time()
        while time.time() - t0 < 12:
            i = [float(q("MEAS:CURR?")) for _ in range(5)]
            print(f"{v:4} V t {time.time()-t0:5.1f} s  I {sum(i)/5*1e9:9.0f} nA  (min {min(i)*1e9:.0f} max {max(i)*1e9:.0f})", flush=True)
            time.sleep(1.0)
        print("   terms:", cmd("cal terms", 0.5).split("\n")[-2 if cmd else -1][:220], flush=True)
finally:
    for c in ("vout 0", "k1 0", "en cos 0", "en lmr 0"): cmd(c, 0.6)
    print("off:", cmd("faults", 0.5).split("counts")[0].replace("\n", " "), flush=True)
