# znoise.py OUT V "cmd;cmd;...": noise of the page reading at rest at V, 12 s per console setting (first 'x' = as it is). sd and spread of the last 9 s.
import sys, time, subprocess, statistics
out, v, cmds = sys.argv[1], sys.argv[2], sys.argv[3].split(";")
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
def rows(t0, t1):
    x = []
    for l in open("D:/pio-build/tmp/spool/readings.log"):
        p = l.split()
        if len(p) == 3 and p[1] != "E" and t0 <= float(p[0]) <= t1: x.append(float(p[2]))
    return x
f = open(out, "a")
def say(s): print(s, flush=True); f.write(s + "\n"); f.flush()
say(f"noise at rest at {v} V, relay closed, 12 s a setting, last 9 s; {time.strftime('%H:%M:%S')}; {sq('SYST:FAUL?')}")
sq("CURR 0.1", f"VOLT {v}", "OUTP ON"); time.sleep(15)
for c in cmds:
    r = zcatch.cout(c, 0.4)[-1:] if c != "x" else ["as it is"]
    time.sleep(12); t = time.time(); x = rows(t - 9, t)
    say(f"{c:22s} {str(r[0]).strip():28s} mean {statistics.mean(x):+6.0f}  sd {statistics.pstdev(x):5.1f}  spread {max(x)-min(x):4.0f} nA  n {len(x)}")
sq("OUTP OFF", "VOLT 0"); say(sq("SYST:FAUL?"))
