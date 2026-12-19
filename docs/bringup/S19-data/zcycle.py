"""Learned zero over output off/on cycles, relay open, 5 V. zcycle.py OUT.txt
Prints the live zero line after each 40 s on period; 30 s off between. It must not climb."""
import sys, time, subprocess
out = open(sys.argv[1], 'w'); sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
def say(s):
    print(s, flush=True); out.write(s + '\n'); out.flush()
def scpi(c):
    return subprocess.run([sys.executable, 'D:/pio-build/tmp/sq.py', c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
say(scpi('SYST:FAUL?')); scpi('VOLT 5')
for n in range(4):
    scpi('OUTP ON'); zcatch.cout('k1 0', 0.5); time.sleep(40)
    z = [l for l in zcatch.cout('cal show zl', 1.0) if 'live' in l]
    say('%s cycle %d on 40 s: %s' % (time.strftime('%H:%M:%S'), n + 1, z[0].strip()[:90] if z else 'no line'))
    scpi('OUTP OFF'); time.sleep(30)
say('end ' + scpi('SYST:FAUL?'))
