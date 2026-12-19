# zscan.py OUT V0 V1 [STEP]: zero between table points. Relay closed, nothing on the posts, band off, learning off.
# Walks up in STEP (0.05 V), 1.6 s settle + 1.1 s mean of the page readings. One line per point as it is read.
import sys, time, subprocess
out, v0, v1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]); st = float(sys.argv[4]) if len(sys.argv) > 4 else 0.05
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
SP = open("D:/pio-build/tmp/spool/readings.log"); SP.seek(0, 2)
def mean(t0):
    x = []
    for l in SP.readlines():
        p = l.split()
        if len(p) == 3 and p[1] != "E" and float(p[0]) >= t0: x.append(float(p[2]))
    return sum(x) / len(x) if x else float("nan")
f = open(out, "w")
def say(s): print(s, flush=True); f.write(s + "\n"); f.flush()
say(f"zero scan {v0} to {v1} V step {st}, relay closed, band off, learning off, 1.6 s + 1.1 s; {time.strftime('%H:%M:%S')}; {sq('SYST:FAUL?')}")
zcatch.cout("cal soak 0 0", 0.4); zcatch.cout("cal learn 0", 0.4)
sq("CURR 0.1", f"VOLT {v0}", "OUTP ON"); time.sleep(12)
n = int(round((v1 - v0) / st)); T = time.time()
for i in range(n + 1):
    if time.time() - T > 262: say("stopped at the time limit"); break
    v = v0 + i * st; sq(f"VOLT {v:.3f}"); time.sleep(1.6); t = time.time(); time.sleep(1.1)
    say(f"{v:6.3f} V  {mean(t):+6.0f} nA")
sq("OUTP OFF", "VOLT 0"); zcatch.cout("cal soak 350 900", 0.4); zcatch.cout("cal learn 1", 0.4)
say(sq("SYST:FAUL?"))
