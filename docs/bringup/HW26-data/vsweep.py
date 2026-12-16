# Every STEP-th DAC code, one triggered 1 PLC Keithley reading each (posts, no load). 10 V range to 11.9 V, then 100 V, 8 points in both.
#   vsweep.py OUT.csv FIRST LAST STEP
import re, subprocess, sys, time, serial
sys.path.insert(0, __file__.replace("\\", "/").rsplit("/", 1)[0])
from kraw import K
L = "C:/Users/CIA/Documents/Lab Interface"
def lab(*a): return subprocess.run([L + "/.venv/Scripts/python.exe", "tools/labctl.py", *a], cwd=L, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=20, creationflags=subprocess.CREATE_NO_WINDOW).stdout.strip()
OUT, A, B = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); STEP = int(sys.argv[4]); N = 1024; V12 = 49900   # code near 11.9 V: 10 V range below, 100 V range above
s = serial.Serial("COM17", 921600, timeout=.001)
def cmd(c, w=.3, until=b"\n> "):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w:
        b += s.read(4096)
        if until and until in b: break
    if not b: raise SystemExit(f"SILENT after [{c}]: state kept")
    return b.decode("utf-8", "replace")
rx = b""
def step(c):
    global rx
    nudge = 0; s.write(f"vset raw {c}\r".encode()); t = time.perf_counter(); pat = re.compile(rb"raw %d\s.*?kHz\)" % c, re.S)
    while not (m := pat.search(rx)):
        rx += s.read(4096)
        if time.perf_counter() - t > .025 * (nudge + 1): nudge += 1; s.write(b"\r" if nudge % 4 else f"\rvset raw {c}\r".encode())   # the WCH-LinkE holds bytes back until more arrive
        if time.perf_counter() - t > 2: raise SystemExit(f"no reply for code {c}: {rx[-200:]}")
    if (b"%d " % c) not in m[0][8 + len(str(c)):]: raise SystemExit(f"wrong code: {m[0]}")
    rx = rx[m.end():]
one = lambda r: " ".join(r.split())
f = open(OUT, "w", newline="\n"); k = None
try:
    if lab("get", "korad_ka3005ps", "output") != "true": lab("set", "korad_ka3005ps", "output", "true", "--confirmed"); time.sleep(3)
    for c in ("clear", "vout 0", "k1 0", "sense 0", "range high", "iset ma 100"): cmd(c)
    cmd("en lmr 1", .7, None); print(one(cmd("en cos 1", .9, None))[:120], flush=True); cmd("acq start", .5, None); print(one(cmd("k1 1", .5, None))[:120], flush=True)
    k = K(); t0 = time.time()
    for rng, codes in ((10, [c for c in range(A, B + 1, STEP) if c <= V12]), (100, [c for c in range(A, B + 1, STEP) if c > V12 - 8 * STEP])):
        n = len(codes)
        if not n: continue
        k.setup(rng, 1, N)
        for c in (":ABOR", ":TRAC:FEED:CONT NEV", ":TRAC:CLE", f":TRAC:POIN {n}", ":SAMP:COUN 1", f":TRIG:COUN {n}", ":TRIG:SOUR BUS", ":TRAC:FEED SENS"): k(c)
        cmd(f"vset raw {codes[0]}"); time.sleep(.5); k.zero(); k(":TRAC:FEED:CONT NEXT"); k(":INIT"); time.sleep(.05)
        for c in codes:
            step(c)
            time.sleep(.004); k("*TRG"); time.sleep(.0235)
        d = k.data(); e = k.err()
        if len(d) != n or e: raise SystemExit(f"got {len(d)} of {n} {e}")
        for c, v in zip(codes, d): f.write(f"{c},{v:.7f},{rng}\n")
        f.flush(); print(f"{time.time() - t0:.0f} s, {rng} V range, {n} points: {d[0]:.6f} to {d[-1]:.6f} V", flush=True)
    print("SWEEP DONE", flush=True)
finally:
    for c, w in (("faults", .3), ("vout 0", .6), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .3), ("en lmr 0", .3)): print(f"[{c}]", one(cmd(c, w, None))[:140], flush=True)
    if k: k.close()
