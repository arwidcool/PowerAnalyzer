# zstatic.py OUT [learn 0|1]: zero by voltage, relay closed, nothing on the posts, band off. Up then down, 14 s a point, mean of the last 5 s.
import sys, time, subprocess
out = sys.argv[1]; learn = sys.argv[2] if len(sys.argv) > 2 else "0"
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
def mean(t0, t1):
    x = []
    for l in open("D:/pio-build/tmp/spool/readings.log"):
        p = l.split()
        if len(p) == 3 and p[1] != "E" and t0 <= float(p[0]) <= t1: x.append(float(p[2]))
    x.sort()
    return (sum(x) / len(x), x[-1] - x[0]) if x else (float("nan"), 0)
f = open(out, "w")
def say(s): print(s, flush=True); f.write(s + "\n"); f.flush()
say(f"zero by voltage, band off, learn {learn}, 14 s a point, last 5 s; {time.strftime('%H:%M:%S')}; {sq('SYST:FAUL?')}")
zcatch.cout("cal soak 0 0", 0.4); zcatch.cout(f"cal learn {learn}", 0.4)
V = [0.5, 0.8, 1.0, 1.2, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 6.5, 8.0, 10.0, 12.0, 15.2]
sq("CURR 0.1", "VOLT 0.5", "OUTP ON"); time.sleep(3)
for v in V + V[-2::-1][:3]:
    sq(f"VOLT {v}"); time.sleep(14); t = time.time(); m, pp = mean(t - 5, t)
    say(f"{v:5.1f} V  {m:+6.0f} nA  spread {pp:4.0f}")
sq("OUTP OFF", "VOLT 0"); zcatch.cout("cal soak 350 900", 0.4); zcatch.cout("cal learn 1", 0.4)
say(sq("SYST:FAUL?"))
