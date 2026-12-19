# zovp.py OUT: checklist Z9. Every step down between the grid voltages, relay closed, nothing on the posts, filter as normal.
# SYST:FAUL? after each step. Stops at the first fault. 11 -> 9 V (the step that tripped on 12-17) ten more times at the end.
import sys, time, socket
out = sys.argv[1]
S = socket.create_connection(("192.168.0.104", 5025), 3); S.settimeout(4); F = S.makefile("rb")
def cmd(c): S.sendall((c + "\n").encode()); time.sleep(0.05)
def ask(c): S.sendall((c + "\n").encode()); return F.readline().decode().strip()
f = open(out, "a")
def say(s): print(s, flush=True); f.write(s + "\n"); f.flush()
fa = ask("SYST:FAUL?")
say(f"step-down OVP test, relay closed; {time.strftime('%H:%M:%S')}; {ask('*IDN?')}; {fa}")
if not fa.startswith("0"): sys.exit(1)
G = [15.2, 15, 13, 11, 9, 7, 5, 3, 1, 0.5]
pairs = [(a, b) for a in G for b in G if b < a] + [(11, 9)] * 10
T0 = time.time(); n = 0; bad = ""
cmd("CURR 0.1"); cmd(f"VOLT {G[0]}"); cmd("OUTP ON"); time.sleep(2.5)
try:
    for a, b in pairs:
        if time.time() - T0 > 270: say("  time limit"); break
        cmd(f"VOLT {a}"); time.sleep(1.6)
        cmd(f"VOLT {b}"); time.sleep(1.2)
        fa = ask("SYST:FAUL?"); v = ask("MEAS:VOLT?"); n += 1
        say(f"  {a:5.1f} -> {b:5.1f} V  out {v}  {fa}")
        if not fa.startswith("0"): bad = fa; break
finally:
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(0.3)
    say(f"steps {n} of {len(pairs)}, " + ("FAULT " + bad if bad else "no fault") + f"; end {ask('SYST:FAUL?')}")
