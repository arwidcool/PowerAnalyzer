# zdip.py OUT: the reading at 6.5 V after a short visit to a lower voltage. From 9.15 V (6 s), down to Vd for D s, up to
# 6.5 V for 5 s. Band off, learning off, relay closed, nothing on the posts. Means of the page readings after arrival.
import sys, time, socket, statistics
out = sys.argv[1]
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
S = socket.create_connection(("192.168.0.104", 5025), 3); S.settimeout(4); F = S.makefile("rb")
def cmd(c): S.sendall((c + "\n").encode())
def ask(c): cmd(c); return F.readline().decode().strip()
def rows(t0, t1):
    x = []
    for l in open("D:/pio-build/tmp/spool/readings.log"):
        p = l.split()
        if len(p) == 3 and p[1] != "E" and t0 <= float(p[0]) <= t1: x.append((float(p[0]), float(p[1]), float(p[2])))
    return x
f = open(out, "a")
def say(s): print(s, flush=True); f.write(s + "\n"); f.flush()
T0 = time.time()
fa = ask("SYST:FAUL?")
say(f"dip test, band off, learning off; {time.strftime('%H:%M:%S')}; {fa}")
if not fa.startswith("0"): sys.exit(1)
zcatch.cout("cal soak 0 0", 0.4); zcatch.cout("cal learn 0", 0.4)
cmd("CURR 0.1"); time.sleep(0.2); cmd("VOLT 9.15"); time.sleep(0.2); cmd("OUTP ON"); time.sleep(8)
say("  Vd    D s   lowest V   0.3-1 s   1-3 s   3-5 s nA")
try:
    for vd, d in ((6.5, 0), (4.0, 1), (2.0, 1), (1.0, 1), (0.3, 1), (0.3, 0.3), (0.3, 3), (1.0, 3), (0.05, 1)):
        if time.time() - T0 > 250: say("  time limit"); break
        cmd("VOLT 9.15"); time.sleep(6)
        ta = time.time()
        if d > 0: cmd(f"VOLT {vd}"); time.sleep(d)
        cmd("VOLT 6.5"); time.sleep(5.6)
        r = rows(ta, time.time())
        low = min(x[1] for x in r)
        arr = next((x[0] for i, x in enumerate(r) if i > 3 and abs(x[1] - 6.5) < 0.01 and x[0] > ta + d), None)
        def m(a, b):
            y = [x[2] for x in r if arr is not None and arr + a <= x[0] < arr + b]
            return f"{statistics.mean(y):+7.0f}" if y else "      ."
        say(f"  {vd:4.2f}  {d:3.1f}   {low:7.3f}   {m(0.3, 1)}  {m(1, 3)}  {m(3, 5)}")
finally:
    cmd("OUTP OFF"); time.sleep(0.2); cmd("VOLT 0")
    zcatch.cout("cal soak 350 900", 0.4); zcatch.cout("cal learn 1", 0.4)
    say(ask("SYST:FAUL?"))
