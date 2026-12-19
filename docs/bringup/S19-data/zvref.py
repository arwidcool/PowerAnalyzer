# zvref.py OUT.txt : does a restart of the 2.5 V reference by EN_VREF cause or clear the disturbed state?
# Output off the whole time, nothing on the posts. Per step the raw sample spread from 'acq stats'.
import os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zdist as z
z.OUT.close(); z.OUT = open(sys.argv[1], "a", encoding="utf-8")
def num(pat, txt):
    m = re.search(pat, txt); return float(m.group(1)) if m else float("nan")
def row(tag, win=2.5):
    z.ask("acq stats"); time.sleep(win); r = z.ask("acq stats"); L = r.splitlines()
    def after(key):
        for k, l in enumerate(L):
            if key in l: return l + " " + (L[k + 1] if k + 1 < len(L) else "")
        return ""
    psu = after("PSU_VMON"); out = after("LDO_VOLT"); low = after("IN0 ")
    d = dict(psu=1000 * num(r"24 V in.*?rms ([\d.]+) V", psu), outr=1000 * num(r"OUT\+.*?rms ([\d.]+) V", out),
             outm=num(r"OUT\+ mean ([-\d.]+) V", out), lowm=num(r"I mean ([-\d.]+) uA", low), lowr=num(r"I mean.*?rms ([\d.]+) uA", low),
             pin0=num(r"IN0.*?mean ([\d.]+) V", low))
    bad = d["psu"] > 15.0
    z.say("%-22s 24 V rms %5.1f mV | OUT+ %7.4f V rms %5.2f mV | LOW pin %.4f V, %7.3f uA rms %.3f | %s  fault %s" % (
          tag, d["psu"], d["outm"], d["outr"], d["pin0"], d["lowm"], d["lowr"], "DISTURBED" if bad else "normal", z.scpi("SYST:FAUL?")[0][:28]))
    return bad
f = z.scpi("SYST:FAUL?")[0]; z.say("fault", f, z.scpi("*IDN?")[0][-22:], "output", z.scpi("OUTP?")[0])
if not f.startswith("0"): sys.exit(1)
z.say("vref ->", z.ask("vref").replace("\r", "").replace("\n", " / ")[:120])
row("start")
for k, off in enumerate((0.05, 0.2, 1.0, 3.0, 0.05, 0.5, 2.0, 5.0)):
    z.ask("vref 0"); time.sleep(off); a = z.ask("vref 1"); time.sleep(1.5)
    bad = row("ref off %.2f s, on" % off)
    if bad:
        for c in ("rails", "supply"): z.say("  ", c, "->", z.ask(c).replace("\r", "").replace("\n", " / ")[:400])
        z.ask("vref 0"); time.sleep(1.0); z.ask("vref 1"); time.sleep(1.5)
        z.say("   restart again:", "still DISTURBED" if row("   after a second restart") else "CLEARED")
z.say("end: vref ->", z.ask("vref").replace("\r", "").replace("\n", " / ")[:120], "| fault", z.scpi("SYST:FAUL?")[0])
