# zopen.py OUT: the zero with the relay open against closed, by voltage. Band off, learning off, hidden reading shown
# ('cal dead 1'). Per voltage: closed 6 s, open 6 s, closed 6 s; mean of the last 2.5 s of each. Nothing on the posts.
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
say(f"relay open against closed, band off, learning off, hidden reading shown; {time.strftime('%H:%M:%S')}; {fa}")
if not fa.startswith("0"): sys.exit(1)
for c in ("cal soak 0 0", "cal learn 0", "cal dead 1"): zcatch.cout(c, 0.3)
cmd("CURR 0.1"); cmd("VOLT 1"); cmd("OUTP ON"); time.sleep(3)
T0 = time.time()
say("     V   closed    open  closed   open - closed nA")
try:
    for v in (1, 2, 3, 5, 8, 12, 15, 5, 1):
        if time.time() - T0 > 240: say("  time limit"); break
        cmd(f"VOLT {v}"); time.sleep(6)
        m = []
        for st in ("k1 1", "k1 0", "k1 1"):
            zcatch.cout(st, 0.2); time.sleep(5.8); te = time.time(); m.append(statistics.mean(rows(te - 2.5, te)))
        say(f"  {v:4.1f}  {m[0]:+7.1f} {m[1]:+7.1f} {m[2]:+7.1f}   {m[1] - (m[0] + m[2]) / 2:+7.1f}")
finally:
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(0.3)
    for c in ("k1 0", "cal dead 0", "cal soak 350 900", "cal learn 1"): zcatch.cout(c, 0.3)
    say(ask("SYST:FAUL?"))
