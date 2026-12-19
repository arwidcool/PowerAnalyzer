# zlive2.py OUT V SECONDS: the learned LOW zero at rest. Relay open, learning on, one voltage, value every 10 s.
import sys, time, socket, re
out, v, dur = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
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
say(f"learned zero at rest, {v} V, relay open, learning on; {time.strftime('%H:%M:%S')}; {fa}")
if not fa.startswith("0"): sys.exit(1)
cmd("CURR 0.1"); cmd(f"VOLT {v}"); cmd("OUTP ON"); time.sleep(6); zcatch.cout("k1 0", 0.3)
t = time.time()
try:
    while time.time() - t < dur:
        a, n = live(); say(f"  {time.time() - t:5.0f} s  live low {a} nA  steps {n}")
        time.sleep(9.4)
finally:
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(0.3)
    say(ask("SYST:FAUL?"))
