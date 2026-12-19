# zhold.py: band off; 5 V 6 s -> 1.217 V 25 s; -> 0.30 V 3 s -> 1.217 V 25 s; -> 6.5 V 20 s after 9.15 V 3 s. Page reading by time after each arrival.
import sys, time, subprocess
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
def rows(t0, t1):
    R = []
    for l in open("D:/pio-build/tmp/spool/readings.log"):
        p = l.split()
        if len(p) == 3 and p[1] != "E" and t0 <= float(p[0]) <= t1: R.append((float(p[0]) - t0, float(p[2])))
    return R
print(sq("SYST:FAUL?"), flush=True)
zcatch.cout("cal soak 0 0", 0.4); zcatch.cout("cal learn 0", 0.4)
sq("CURR 0.1", "VOLT 5", "OUTP ON"); time.sleep(6)
for name, pre, v, hold in (("5 -> 1.217", None, 1.217, 25), ("0.30 -> 1.217", (0.30, 3), 1.217, 25), ("9.15 -> 6.5", (9.15, 3), 6.5, 20), ("6.5 -> 9.87", None, 9.87, 20)):
    if pre: sq(f"VOLT {pre[0]}"); time.sleep(pre[1])
    sq(f"VOLT {v}"); t = time.time(); time.sleep(hold)
    R = rows(t, t + hold); out = []
    for a, b in ((1, 2), (2, 4), (4, 8), (8, 14), (14, hold)):
        x = [r[1] for r in R if a <= r[0] < b]
        out.append(f"{a}-{b} s {sum(x)/len(x):+5.0f}" if x else f"{a}-{b} s .")
    print(f"{name:14s}: " + ", ".join(out) + " nA", flush=True)
sq("OUTP OFF", "VOLT 0")
zcatch.cout("cal soak 350 900", 0.4); zcatch.cout("cal learn 1", 0.4)
print(sq("SYST:FAUL?"), flush=True)
