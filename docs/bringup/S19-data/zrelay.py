# zrelay.py OUT: checklist Z6. At 1, 5 and 15 V: relay closed, open, closed, open; mean and worst of the page readings over
# the last 2 s of each 6 s state, and the worst reading in the first second after each switch. Filter and learning as normal.
import sys, time, socket, statistics
out = sys.argv[1]
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
S = socket.create_connection(("192.168.0.104", 5025), 3); S.settimeout(4); F = S.makefile("rb")
def cmd(c): S.sendall((c + "\n").encode()); time.sleep(0.05)
def ask(c): S.sendall((c + "\n").encode()); return F.readline().decode().strip()
def rows(t0, t1):
    x = []
    for l in open("D:/pio-build/tmp/spool/readings.log"):
        p = l.split()
        if len(p) == 3 and p[1] != "E" and t0 <= float(p[0]) <= t1: x.append(float(p[2]))
    return x
f = open(out, "a")
def say(s): print(s, flush=True); f.write(s + "\n"); f.flush()
fa = ask("SYST:FAUL?")
say(f"relay test, filter and learning on; {time.strftime('%H:%M:%S')}; {fa}")
if not fa.startswith("0"): sys.exit(1)
cmd("CURR 0.1"); cmd("VOLT 1"); cmd("OUTP ON"); time.sleep(3)
try:
    for v in (1, 5, 15):
        cmd(f"VOLT {v}"); time.sleep(8)
        for st in ("closed", "open", "closed", "open"):
            ts = time.time()
            zcatch.cout("k1 1" if st == "closed" else "k1 0", 0.2)
            time.sleep(6 - (time.time() - ts)); te = time.time()
            a = rows(ts + 0.1, ts + 1.1); b = rows(te - 2, te)
            say(f"  {v:4.1f} V {st:6s} first 1 s worst {max(a, key=abs):+7.1f}   last 2 s mean {statistics.mean(b):+6.1f} worst {max(b, key=abs):+6.1f} nA  n {len(b)}")
        zcatch.cout("k1 1", 0.2)
finally:
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(0.3); zcatch.cout("k1 0", 0.2)
    say(ask("SYST:FAUL?"))
