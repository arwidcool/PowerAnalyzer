# znoisev.py OUT [dwell s]: noise of the page reading (0.11 s rows) at rest per voltage, relay closed, nothing on the posts.
# Each voltage: dwell (default 9 s), sd / spread / mean of the last 5 s. One line per voltage, written as it is measured.
import sys, time, subprocess, statistics
out = sys.argv[1]; dwell = float(sys.argv[2]) if len(sys.argv) > 2 else 9.0
SP = "D:/pio-build/tmp/spool/readings.log"
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
f = open(out, "w")
def w(s): print(s, flush=True); f.write(s + "\n"); f.flush()
fl = sq("SYST:FAUL?")
if '-> 0' not in fl: w("FAULT BEFORE TEST, stopped: " + fl); sys.exit(1)
w("noise at rest per voltage, relay closed, last 5 s of %g s; %s; %s" % (dwell, time.strftime("%m-%d %H:%M:%S"), fl))
sq("CURR 0.1", "VOLT 0.5", "OUTP ON"); time.sleep(3)
try:
    for v in [0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 15.2]:
        sq("VOLT %g" % v); time.sleep(dwell); t1 = time.time()
        r = []
        for l in open(SP, "rb").read()[-60000:].decode("ascii", "ignore").splitlines():
            p = l.split()
            if len(p) == 3 and p[1] != "E":
                try:
                    if t1 - 5.0 <= float(p[0]) <= t1: r.append((float(p[1]), float(p[2])))
                except ValueError: pass
        i = [x[1] for x in r]
        w("V %5.2f  n %3d  mean %7.1f  sd %6.1f  min %7.1f  max %7.1f  nA  vread %.3f" % (v, len(i), statistics.mean(i), statistics.pstdev(i), min(i), max(i), statistics.mean(x[0] for x in r)))
finally:
    sq("OUTP OFF", "VOLT 0"); w(sq("OUTP?", "SYST:FAUL?").replace("\n", " | "))
