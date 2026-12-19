"""Level after one visit to 0 V, band off: what the capacitor model misses. zdeep.py OUT [VOLT] [ZERO_S] [REST_S] [VOLT_BEFORE]"""
import sys, time, subprocess, io
out = sys.argv[1]; V = float(sys.argv[2]) if len(sys.argv) > 2 else 5.0
PRE = float(sys.argv[5]) if len(sys.argv) > 5 else None
ZS = float(sys.argv[3]) if len(sys.argv) > 3 else 3.0; RS = float(sys.argv[4]) if len(sys.argv) > 4 else 150.0
SP = "D:/pio-build/tmp/spool/readings.log"
def sq(c):
    return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", c], capture_output=True, text=True, timeout=10, creationflags=0x08000000).stdout.strip()
def rows(t0, t1):
    r = []
    for l in io.open(SP, encoding="utf-8", errors="ignore"):
        p = l.split()
        if len(p) == 3 and p[1] != "E":
            try:
                t = float(p[0])
                if t0 <= t < t1: r.append((t, float(p[1]), float(p[2])))
            except ValueError: pass
    return r
f = io.open(out, "w", encoding="utf-8")
def say(s):
    print(s, flush=True); f.write(s + "\n"); f.flush()
say("fault before: " + sq("SYST:FAUL?"))
sq("CURR 0.1"); sq("VOLT %.3f" % (V if PRE is None else PRE)); sq("OUTP ON"); time.sleep(40)
t = time.time(); b = rows(t - 5, t); base = sum(x[2] for x in b) / max(1, len(b))
say("rest before at %.1f V: %.0f nA (%d readings)" % (V, base, len(b)))
if ZS > 0:
    sq("VOLT 0"); time.sleep(ZS)
sq("VOLT %.3f" % V); t0 = time.time()
edges = [0.5, 1, 2, 4, 8, 15, 30, 60, 100, 150]; lo = 0.2
for e in [x for x in edges if x <= RS]:
    while time.time() < t0 + e + 0.3: time.sleep(0.2)
    r = rows(t0 + lo, t0 + e)
    if r: say("%5.1f-%5.1f s: %7.0f nA  (min %.0f max %.0f, n %d)" % (lo, e, sum(x[2] for x in r) / len(r), min(x[2] for x in r), max(x[2] for x in r), len(r)))
    lo = e
say("fault after: " + sq("SYST:FAUL?") + "  " + time.strftime("%H:%M:%S"))
