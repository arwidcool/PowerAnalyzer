# zuz2.py OUT PORT: proof of the manual zero. Relay closed, nothing on the posts. Per voltage: settle 10 s, mean of 4 s (A),
# a known 500 nA offset put in ('cal uz 500'), mean of 4 s (B), Zero through the page (/cmd), 0.3 s, mean of 4 s (C).
import sys, time, subprocess, statistics, json, urllib.request
out, port = sys.argv[1], sys.argv[2]
SP = "D:/pio-build/tmp/spool/readings.log"
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
def con(c): return subprocess.run([sys.executable, "zknob.py", c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()[-40:]
def mean(sec):
    time.sleep(sec + 0.3); t1 = time.time(); r = []
    for l in open(SP, "rb").read()[-40000:].decode("ascii", "ignore").splitlines():
        p = l.split()
        if len(p) == 3 and p[1] != "E":
            try:
                if t1 - sec <= float(p[0]) <= t1: r.append(float(p[2]))
            except ValueError: pass
    return statistics.mean(r)
def zero():
    q = urllib.request.Request("http://127.0.0.1:%s/cmd" % port, data=json.dumps({"con": "cal uz"}).encode(), headers={"Content-Type": "application/json"})
    return urllib.request.urlopen(q, timeout=3).status
f = open(out, "w")
def w(s): print(s, flush=True); f.write(s + "\n"); f.flush()
fl = sq("SYST:FAUL?")
if '-> 0' not in fl: w("FAULT BEFORE TEST, stopped: " + fl); sys.exit(1)
w("manual zero proof, relay closed; %s; %s" % (time.strftime("%m-%d %H:%M:%S"), fl))
sq("CURR 0.1", "VOLT 2", "OUTP ON"); time.sleep(3)
try:
    for v in [2, 5, 12, 15]:
        sq("VOLT %g" % v); time.sleep(10); a = mean(4); con("cal uz 500"); time.sleep(0.5); b = mean(4); st = zero(); time.sleep(0.3); c = mean(4)
        w("V %5.2f  A as it was %7.1f nA   B with 500 nA put in %7.1f nA   C after Zero (http %s) %7.1f nA" % (v, a, b, st, c))
finally:
    sq("OUTP OFF", "VOLT 0"); w(sq("OUTP?", "SYST:FAUL?").replace("\n", " | "))
