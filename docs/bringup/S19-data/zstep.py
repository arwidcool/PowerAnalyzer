# How fast does the current zero settle after a voltage step, relay open? Steps over the console, every sample over Ethernet.
#   zstep.py IP RANGE DWELL_MS OUT.csv [up|down|both]     CSV: ms, V, uA (0.5 ms means, raw: no line, no table)
import socket, sys, threading, time, numpy as np
ip, rng, dwell, out = sys.argv[1], sys.argv[2], float(sys.argv[3]) / 1e3, sys.argv[4]; way = sys.argv[5] if len(sys.argv) > 5 else "up"
PTS = [0, .5, 1, 1.5, 2, 2.4, 2.5, 2.6, 2.7, 2.8, 2.9, 3, 3.1, 3.2, 3.28, 3.3, 3.4, 3.6, 4, 4.5, 4.8] + [5 + k / 2 for k in range(21)] + [15.2]
CH = {"low": 0, "mid": 1, "high": 2}[rng]; SH = {"low": 201.7, "mid": 2.017, "high": .0201}[rng]   # V per A after the gain, about
c = socket.create_connection((ip, 5024), 3); c.settimeout(.05)
def cmd(x, w=.15):
    c.sendall((x + "\r\n").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w:
        try: b += c.recv(4096)
        except socket.timeout: pass
    return " ".join(b.decode("utf-8", "replace").split())
raw = bytearray(); stop = False
def rx():
    s = socket.create_connection((ip, 5026), 3); s.settimeout(1)
    while not stop:
        try: raw.extend(s.recv(1 << 16))
        except socket.timeout: pass
    s.close()
try:
    for x in ("vout 0", "k1 0", "sense 0", "iset ma 100", "range " + rng): cmd(x)
    cmd("en lmr 1", .7); r = cmd("en cos 1", 1)
    if "refused" in r: raise SystemExit(r)
    cmd("acq start", .5); th = threading.Thread(target=rx); th.start(); time.sleep(.5)
    seq = PTS if way == "up" else PTS[::-1] if way == "down" else PTS + PTS[::-1]
    for v in seq: c.sendall(f"vout {v:.2f}\r\n".encode()); time.sleep(dwell)
    time.sleep(.2); stop = True; th.join()
finally:
    stop = True
    for x in ("vout 0", "acq stop", "range auto", "en cos 0", "en lmr 0"): cmd(x, .4)
    print(cmd("faults", .3)[:160], flush=True)
B = 400; n = {}; p = raw.find(b"PAS1"); acc = {}
while p + 64 <= len(raw):
    h = np.frombuffer(raw, "<u4", 5, p); cnt = int(np.frombuffer(raw, "<u2", 1, p + 20)[0]); hb, fb = np.frombuffer(raw, "<u2", 2, p + 4); fb = int(np.frombuffer(raw, "<u4", 1, p + 8)[0])
    if len(n) == 0: pass
    if cnt and p + fb <= len(raw):
        # header: magic, proto+hdr, frame bytes, seq, run, first, count+flags
        hh = np.frombuffer(raw, "<u4", 16, p); first = int(np.frombuffer(raw, "<u4", 1, p + 20)[0]); cnt = int(np.frombuffer(raw, "<u2", 1, p + 24)[0])
        co = np.frombuffer(raw, "<u2", cnt, p + 64); fl = np.frombuffer(raw, "u1", cnt, p + 64 + 2 * cnt); ix = (first + np.arange(cnt)) // B; ok = (fl & 0x30) == 0
        for ch in (CH, 3):
            m = ok & ((fl & 7) == ch)
            for b in np.unique(ix): a = acc.setdefault(int(b), {}).setdefault(ch, [0, 0]); k = m & (ix == b); a[0] += int(co[k].sum()); a[1] += int(k.sum())
    p += fb
ks = sorted(k for k in acc if all(acc[k].get(c, [0, 0])[1] for c in (CH, 3))); lsb = 2.5 / 65536
with open(out, "w") as f:
    for k in ks:
        a = acc[k]; f.write(f"{(k - ks[0]) * .5:.1f},{a[3][0] / a[3][1] * lsb / .153976:.5f},{(a[CH][0] / a[CH][1] * lsb - .05008) / 20 / (200 if CH == 0 else 2 if CH == 1 else .02) * 1e6:.4f}\n")
print(len(ks), "bins of 0.5 ms ->", out, flush=True)
