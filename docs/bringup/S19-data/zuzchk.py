import sys, time, re, subprocess
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
def sq(*c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", *c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
def live():
    t = zcatch.cout("cal show zl", 1.5); t = t if isinstance(t, str) else "\n".join(t)
    m = re.search(r"live low (-?\d+)", t); return m.group(1) if m else "?" + t[:80].replace("\n", " ")
def terms():
    t = zcatch.cout("cal terms", 0.6); t = t if isinstance(t, str) else "\n".join(t)
    m = re.search(r"cap: na (-?\d+)\s+model (-?\d+)\s+dut (-?\d+)", t); return m.groups() if m else t[:80]
sq("CURR 0.1", "VOLT 12", "OUTP ON"); time.sleep(10)
for i in range(3):
    print("live", live(), "terms na/model/dut", terms(), flush=True)
    zcatch.cout("cal uz", 0.3); time.sleep(1.5)
    print("  after zero: live", live(), "terms", terms(), flush=True)
sq("OUTP OFF", "VOLT 0"); print(sq("OUTP?", "SYST:FAUL?").replace("\n", " | "), flush=True)
