# zcatch.py OUT.txt snap TAG | check TAG | reboot N
# Catch kit for the disturbed state (run log 26.215): is the board in it, what do independent readings say, what clears it.
# Output off the whole time. One line per reading, written at once.
import os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pspool, zdist as z
z.OUT.close(); z.OUT = open(sys.argv[1], "a", encoding="utf-8")
LAB = r"C:\Users\CIA\Documents\Lab Interface"
def cout(cmd, wait=1.2):
    t0 = time.time(); pspool.con(cmd); time.sleep(wait); out = []
    for t, x in pspool.conlines(t0):
        x = x.rstrip()
        if x.startswith("> "): x = x[2:]
        if x.strip() and x.strip() != cmd: out.append(x)
    return out
def num(pat, txt, k=1):
    m = re.search(pat, txt); return float(m.group(k)) if m else float("nan")
def state(win=3.0):
    cout("acq stats", 0.6); time.sleep(win); t = "\n".join(cout("acq stats", 1.0))
    d = dict(in4=1000 * num(r"IN4 .*?rms ([\d.]+) V", t), in3=1000 * num(r"IN3 .*?rms ([\d.]+) V", t),
             in0=1000 * num(r"IN0 .*?rms ([\d.]+) V", t), in0m=1000 * num(r"IN0 .*?mean ([\d.]+) V", t))
    d["bad"] = d["in3"] > 0.5 or d["in4"] > 1.2; d["ok"] = d["in3"] == d["in3"]
    return d
def fmt(d):
    return "pin rms mV: OUT+ %.3f, 24 V %.3f, LOW %.3f (mean %.2f) -> %s" % (d["in3"], d["in4"], d["in0"], d["in0m"],
           "no reading" if not d["ok"] else "DISTURBED" if d["bad"] else "normal")
def korad(q):
    try:
        r = subprocess.run([LAB + r"\.venv\Scripts\python.exe", "tools/labctl.py", "get", "korad_ka3005ps", q], cwd=LAB,
                           capture_output=True, text=True, timeout=25, stdin=subprocess.DEVNULL, creationflags=0x08000000)
        return (r.stdout.strip().splitlines() or ["?"])[-1]
    except Exception as e: return "? " + type(e).__name__
def rails(n=25):
    a, b = [], []
    for _ in range(n):
        t = " ".join(cout("rails", 0.6)); x = num(r"24 V in ([\d.]+) V", t); y = num(r"TPC ([\d.]+) V", t)
        if x == x: a.append(x)
        if y == y: b.append(y)
    def ms(v):
        if len(v) < 3: return "n %d" % len(v)
        m = sum(v) / len(v); return "mean %.3f sd %.1f mV (n %d, %.3f to %.3f)" % (m, 1000 * (sum((q - m) ** 2 for q in v) / (len(v) - 1)) ** 0.5, len(v), min(v), max(v))
    return "24 V by the MCU's ADC: %s | by the fast ADC: %s" % (ms(a), ms(b))
def snap(tag):
    d = state(); z.say("%-16s %s | fault %s" % (tag, fmt(d), z.scpi("SYST:FAUL?")[0][:24]))
    z.say("   KORAD", korad("vout"), "V", " ".join(korad("iout") for _ in range(4)), "A")
    z.say("  ", rails())
    for c in ("ads", "eth", "cores", "supply", "spi", "cmp"):
        z.say("   %s: %s" % (c, " / ".join(s.strip() for s in cout(c, 1.5))[:330]))
    return d
def wait_boot(maxs=30):
    t0 = time.time()
    while time.time() - t0 < maxs:
        try:
            if z.scpi("*IDN?")[0].strip(): break
        except Exception: pass
        time.sleep(0.5)
    while time.time() - t0 < maxs:
        if cout("ver", 0.8): return time.time() - t0
        time.sleep(0.5)
    return -1.0
def clears():
    for name, steps in (("reference restart", (("vref 0", 1.0), ("vref 1", 1.5), ("clear", 0.5))),
                        ("pump off and on", (("pump 0", 1.5), ("pump 1", 2.5))),
                        ("stream stop and start", (("acq stop", 1.0), ("acq start", 2.5))),
                        ("MCU reset", (("reboot", 3.0),))):
        for c, w in steps: cout(c, w)
        if name == "MCU reset": z.say("   back after %.1f s" % wait_boot())
        d = state(); z.say("   after %-22s %s" % (name + ":", fmt(d)))
        if d["ok"] and not d["bad"]: z.say("   CLEARED by", name); return name
    return None
mode, arg = sys.argv[2], sys.argv[3]
if mode == "snap": sys.exit(3 if snap(arg)["bad"] else 0)
if mode == "check":
    z.say("%-16s back after %.1f s" % (arg, wait_boot())); d = state(); z.say("%-16s %s | %s" % (arg, fmt(d), z.scpi("*IDN?")[0][-22:]))
    if not d["bad"]: sys.exit(0)
    snap(arg + " CAUGHT"); sys.exit(4 if clears() else 3)
if mode == "reboot":
    for k in range(int(arg)):
        cout("reboot", 2.5); w = wait_boot(); d = state(); z.say("reboot %-2d back after %4.1f s  %s" % (k + 1, w, fmt(d)))
        if d["bad"]:
            snap("reboot %d CAUGHT" % (k + 1)); sys.exit(4 if clears() else 3)
