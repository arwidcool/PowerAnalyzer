# zphase.py OUT.txt : does a wrong charge pump phase give the disturbed state? 3.0 V, nothing on the posts.
# Per pump phase: raw OUT+ sample spread and the raw LOW mean from 'acq stats'. Ends with a KORAD power cycle,
# so the board starts again with its own phase.
import os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zdist as z
z.OUT.close(); z.OUT = open(sys.argv[1], "a", encoding="utf-8")
def num(pat, txt):
    m = re.search(pat, txt); return m.group(1) if m else "?"
def row(tag):
    z.ask("acq stats"); time.sleep(2.5); r = z.ask("acq stats")
    o = [l for l in r.splitlines() if "OUT+" in l][:1]; i = [l for l in r.splitlines() if "I mean" in l][:1]
    o = o[0] if o else ""; i = i[0] if i else ""
    z.say("%-16s OUT+ rms %s V min %s max %s | LOW mean %s uA rms %s uA" % (tag, num(r"rms ([\d.]+) V", o), num(r"min ([\d.]+) V", o),
          num(r"max ([\d.]+) V", o), num(r"I mean ([-\d.]+) uA", i), num(r"rms ([\d.]+) uA", i)))
f = z.scpi("SYST:FAUL?")[0]; z.say("fault", f, z.scpi("*IDN?")[0][-22:])
if not f.startswith("0"): sys.exit(1)
z.say("pump ->", z.ask("pump").replace("\r", "").replace("\n", " / ")[:300])
z.scpi("CURR 0.1", "VOLT 3.0", "OUTP ON"); time.sleep(8)
row("as started")
for ns in (0, 250, 500, 750, 1000, 1250, 1500, 1750, 2000, 2250):
    a = z.ask("pump phase %d" % ns).replace("\r", "").replace("\n", " ")[:70]; time.sleep(0.8)
    row("phase %4d ns" % ns)
    if ns == 0: z.say("   answer:", a)
z.scpi("OUTP OFF", "VOLT 0"); z.ask("k1 0"); z.say("off, fault", z.scpi("SYST:FAUL?")[0])
if z.korad("false"):
    time.sleep(4); z.korad("true"); t0 = time.time()
    while time.time() - t0 < 40:
        try:
            if z.scpi("*IDN?")[0]: z.say("board answers %.1f s after power on" % (time.time() - t0)); break
        except OSError: time.sleep(0.5)
    while time.time() - t0 < 20: time.sleep(0.5)
    z.scpi("CURR 0.1", "VOLT 3.0", "OUTP ON"); time.sleep(8); row("after power on"); z.scpi("OUTP OFF", "VOLT 0"); z.say("off, fault", z.scpi("SYST:FAUL?")[0])
