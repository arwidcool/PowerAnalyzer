"""0 V visit test from a fixed start: 75 s relay open at 5 V (zero learns), 30 s off (idle zero), then the test. zpre.py OUT"""
import sys, time, subprocess
out = sys.argv[1]
def sq(c): return subprocess.run([sys.executable, "D:/pio-build/tmp/sq.py", c], capture_output=True, text=True, timeout=10, creationflags=0x08000000).stdout.strip()
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
def zl(): return [l.strip()[-46:] for l in zcatch.cout('cal show zl', 0.8) if 'live' in l]
print("fault", sq("SYST:FAUL?"), flush=True)
sq("CURR 0.1"); sq("VOLT 5"); sq("OUTP ON"); zcatch.cout('k1 0', 0.5); time.sleep(75)
print("learned", zl(), flush=True)
sq("OUTP OFF"); time.sleep(30)
print("after off", zl(), time.strftime("%H:%M:%S"), flush=True)
