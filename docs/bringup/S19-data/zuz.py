# zuz.py OUT PORT: manual zero check. Relay closed, nothing on the posts. Per voltage: settle 8 s, mean of 3 s before,
# Zero through the page's /cmd (the button's path), 1.5 s, mean of 3 s after. One line per voltage as measured.
import sys, time, subprocess, statistics, json, urllib.request
out, port = sys.argv[1], sys.argv[2]
SP = "D:/pio-build/tmp/spool/readings.log"
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
def mean(sec):
    t1 = time.time(); r = []
    for l in open(SP, "rb").read()[-40000:].decode("ascii", "ignore").splitlines():
        p = l.split()
        if len(p) == 3 and p[1] != "E":
            try:
                if t1 - sec <= float(p[0]) <= t1: r.append(float(p[2]))
            except ValueError: pass
    return statistics.mean(r), statistics.pstdev(r), len(r)
def zero():
    q = urllib.request.Request("http://127.0.0.1:%s/cmd" % port, data=json.dumps({"con": "cal uz"}).encode(), headers={"Content-Type": "application/json"})
    return urllib.request.urlopen(q, timeout=3).status
f = open(out, "w")
def w(s): print(s, flush=True); f.write(s + "\n"); f.flush()
fl = sq("SYST:FAUL?")
if '-> 0' not in fl: w("FAULT BEFORE TEST, stopped: " + fl); sys.exit(1)
w("manual zero check, relay closed; %s; %s" % (time.strftime("%m-%d %H:%M:%S"), fl))
sq("CURR 0.1", "VOLT 2", "OUTP ON"); time.sleep(3)
try:
    for v in [2, 5, 9, 12, 15, 5]:
        sq("VOLT %g" % v); time.sleep(8); a = mean(3); st = zero(); time.sleep(1.5); time.sleep(3); b = mean(3)
        w("V %5.2f  before %7.1f nA (sd %5.1f, n %d)  zero http %s  after %7.1f nA (sd %5.1f, n %d)" % (v, a[0], a[1], a[2], st, b[0], b[1], b[2]))
finally:
    sq("OUTP OFF", "VOLT 0"); w(sq("OUTP?", "SYST:FAUL?").replace("\n", " | "))
