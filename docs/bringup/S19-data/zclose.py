"""Reading after the output relay closes, nothing on the posts. zclose.py OUT.txt
At 2, 6.5 and 12 V: relay open 12 s, close, then the page readings for 8 s. One line per close, live."""
import sys, time, subprocess
out = open(sys.argv[1], 'w'); sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
SPOOL = 'D:/pio-build/tmp/spool/readings.log'
def say(s):
    print(s, flush=True); out.write(s + '\n'); out.flush()
def scpi(c):
    return subprocess.run([sys.executable, 'D:/pio-build/tmp/sq.py', c], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
def rows(t0, t1):
    v = []
    with open(SPOOL, 'rb') as f:
        f.seek(0, 2); f.seek(max(0, f.tell() - 40000))
        for ln in f.read().decode('ascii', 'ignore').splitlines()[1:]:
            p = ln.split()
            if len(p) == 3 and p[1] != 'E':
                try:
                    t = float(p[0])
                    if t0 <= t < t1: v.append(float(p[2]))
                except ValueError: pass
    return v
f = scpi('SYST:FAUL?'); say(f)
if '0,' not in f: sys.exit(1)
scpi('CURR 0.1'); scpi('VOLT 2'); scpi('OUTP ON')
for v in (2, 6.5, 12, 6.5, 2):
    zcatch.cout('k1 0', 0.3); scpi('VOLT %g' % v); time.sleep(12)
    zcatch.cout('k1 1', 0.2); t = time.time(); time.sleep(8.3)
    w = [rows(t + a, t + b) for a, b in ((0, 0.5), (0.5, 1), (1, 2), (2, 4), (4, 8))]
    say('%5.1f V close: ' % v + ' | '.join('%s %5.0f' % (n, sum(x) / len(x) if x else float('nan')) for n, x in zip(('0-0.5 s', '0.5-1 s', '1-2 s', '2-4 s', '4-8 s'), w)) + ' nA, top %.0f' % max(max(x) for x in w if x))
scpi('OUTP OFF'); scpi('VOLT 0'); say('end ' + scpi('SYST:FAUL?') + ' ' + time.strftime('%H:%M:%S'))
