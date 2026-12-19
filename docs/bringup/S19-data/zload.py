# zload.py OUT.txt : in the disturbed state, does any load the firmware can switch clear it? Output off at the end.
import os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = [sys.argv[0], sys.argv[1], "none", "0"]
import zcatch as k
z = k.z
def sense():
    t = " ".join(k.cout("ads", 1.5)); return "SENSE- %.4f V, ref %.4f V" % (k.num(r"SENSE-\s+([\d.]+) V", t), k.num(r"VREF\s+([\d.]+) V", t))
def pump(n=12):
    v = []
    for _ in range(n):
        t = " ".join(k.cout("pump", 0.6)); m = re.findall(r"([\d.]+) V", t)
        if m: v.append(tuple(float(q) for q in m[:3]))
    return "pump prints: " + (" | ".join("%.3f" % q[0] for q in v[:12]) if v else "no voltage") + ("  (line: %s)" % t[:110])
d = k.state(); z.say("start: %s | %s | fault %s" % (k.fmt(d), sense(), z.scpi("SYST:FAUL?")[0][:20]))
z.say("  ", pump())
for name, on, off, hold in (("output on at 5 V", ("OUTP ON", "VOLT 5"), ("VOLT 0", "OUTP OFF"), 3.0),):
    for c in on: z.scpi(c)
    time.sleep(hold); d1 = k.state(2.0)
    for c in off: z.scpi(c)
    time.sleep(2.5); d2 = k.state(); z.say("%-22s during: %s" % (name, k.fmt(d1))); z.say("%-22s after:  %s" % (name, k.fmt(d2)))
for name, on, off in (("calsw", "calsw 1", "calsw 0"), ("dis", "dis 1", "dis 0"), ("self-test", "selftest", None)):
    k.cout(on, 1.5)
    if off: k.cout(off, 1.0)
    d = k.state(); z.say("%-22s after:  %s" % (name, k.fmt(d)))
z.say("end: %s | fault %s | OUTP? %s" % (sense(), z.scpi("SYST:FAUL?")[0][:20], z.scpi("OUTP?")[0]))
