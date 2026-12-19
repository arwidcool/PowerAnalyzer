"""Rest at 5 V, hop to HI for HOP_S, optional stop at 0 V, back to 5 V; band off. zhop.py OUT HI HOP_S ZERO_S [REST_S]"""
import sys, time, subprocess, io
out, HI, HS, ZS = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]); RS = float(sys.argv[5]) if len(sys.argv) > 5 else 15.0
SP = "D:/pio-build/tmp/spool/readings.log"
def sq(c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", c], capture_output=True, text=True, timeout=10, creationflags=0x08000000).stdout.strip()
def rows(t0, t1):
    r = []
    for l in io.open(SP, encoding="utf-8", errors="ignore"):
        p = l.split()
        if len(p) == 3 and p[1] != "E":
            try:
                t = float(p[0])
                if t0 <= t < t1: r.append(float(p[2]))
            except ValueError: pass
    return r
f = io.open(out, "w", encoding="utf-8")
def say(s):
    print(s, flush=True); f.write(s + "\n"); f.flush()
say("fault before: " + sq("SYST:FAUL?"))
sq("CURR 0.1"); sq("VOLT 5"); sq("OUTP ON"); time.sleep(40)
t = time.time(); b = rows(t - 5, t); base = sum(b) / max(1, len(b))
say("rest before at 5 V: %.0f nA" % base)
sq("VOLT %.3f" % HI); time.sleep(HS)
if ZS > 0:
    sq("VOLT 0"); time.sleep(ZS)
sq("VOLT 5"); t0 = time.time(); lo = 0.2
for e in [x for x in (0.5, 1, 2, 4, 8, 15, 30, 60) if x <= RS]:
    while time.time() < t0 + e + 0.3: time.sleep(0.2)
    r = rows(t0 + lo, t0 + e)
    if r: say("%5.1f-%5.1f s: %7.0f nA, against the rest before %+5.0f" % (lo, e, sum(r) / len(r), sum(r) / len(r) - base))
    lo = e
say("fault after: " + sq("SYST:FAUL?") + "  " + time.strftime("%H:%M:%S"))
