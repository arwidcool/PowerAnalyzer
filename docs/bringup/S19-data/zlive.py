# zlive.py OUT: does the live zero learn from step tails. Relay open, learning on (as shipped), band as shipped.
# 1 V 20 s, 15.2 V 40 s, 1 V 30 s, 8 V 30 s; the learned LOW value ('cal show zl', first line) every 2.5 s.
import sys, time, socket, re
out = sys.argv[1]
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
S = socket.create_connection(("192.168.0.104", 5025), 3); S.settimeout(4); F = S.makefile("rb")
def cmd(c): S.sendall((c + "\n").encode()); time.sleep(0.05)
def ask(c): S.sendall((c + "\n").encode()); return F.readline().decode().strip()
f = open(out, "a")
def say(s): print(s, flush=True); f.write(s + "\n"); f.flush()
def live():
    for l in zcatch.cout("cal show zl", 0.5):
        m = re.search(r"live low (-?\d+).*learned (\d+)", l)
        if m: return int(m.group(1)), int(m.group(2))
    return None, None
fa = ask("SYST:FAUL?")
say(f"live zero against steps, relay open, learning on; {time.strftime('%H:%M:%S')}; {fa}")
if not fa.startswith("0"): sys.exit(1)
cmd("CURR 0.1"); cmd("VOLT 1"); cmd("OUTP ON"); time.sleep(6); zcatch.cout("k1 0", 0.3)
T0 = time.time()
try:
    for v, d in ((1, 20), (15.2, 40), (1, 30), (8, 30)):
        cmd(f"VOLT {v}"); t = time.time(); row = []
        while time.time() - t < d:
            a, n = live(); row.append(f"{time.time() - t:.0f}s {a}")
            time.sleep(1.9)
        say(f"  {v:5.1f} V  live low nA: " + " | ".join(row) + f"   (steps {n})")
finally:
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(0.3)
    say(ask("SYST:FAUL?"))
