# zz4.py OUT [open | down <s>]: 'down <s>' = only the way down, after <s> at 15.2 V.
# zz4.py OUT [open]: checklist Z4 (relay closed) or Z3 (open, hidden reading shown). 0.5, 1 to 15 in 1 V steps, 15.2 V, up then
# down, 6.5 s per point, mean and worst of the page readings over the last 2 s. Firmware as it is: filter on, learning on.
import sys, time, socket, statistics
out = sys.argv[1]; opn = len(sys.argv) > 2 and sys.argv[2] == "open"
down = len(sys.argv) > 2 and sys.argv[2] == "down"; dwell = float(sys.argv[3]) if len(sys.argv) > 3 else 60.0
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
say(f"zero by voltage, relay {'open, hidden reading shown' if opn else 'closed'}, filter on, learning on; {time.strftime('%H:%M:%S')}; {ask('*IDN?')}; {fa}")
if not fa.startswith("0"): sys.exit(1)
G = [0.5] + list(range(1, 16)) + [15.2]
cmd("CURR 0.1"); cmd("VOLT 0.5"); cmd("OUTP ON"); time.sleep(1)
if opn: zcatch.cout("k1 0", 0.2); zcatch.cout("cal dead 1", 0.2)
T0 = time.time(); worst = 0.0; n = 0
try:
    if down:   # a long stay at the top first
        cmd("VOLT 15.2"); time.sleep(dwell)
    for v in (G[::-1][1:] if down else G + G[::-1][1:]):
        if time.time() - T0 > 265: say("  time limit"); break
        cmd(f"VOLT {v}"); time.sleep(6.5); te = time.time(); x = rows(te - 2, te)
        m = statistics.mean(x); n += 1
        if abs(m) > abs(worst): worst = m
        say(f"  {v:5.1f} V  mean {m:+6.1f}  worst reading {max(x, key=abs):+6.1f} nA  n {len(x)}")
finally:
    if opn: zcatch.cout("cal dead 0", 0.2)
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(0.3); zcatch.cout("k1 0", 0.2)
    say(f"points {n}, worst 2 s mean {worst:+.1f} nA; {ask('SYST:FAUL?')}")
