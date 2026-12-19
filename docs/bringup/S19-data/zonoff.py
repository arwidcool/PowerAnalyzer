"""Reading after switch-on, relay closed, nothing on the posts. zonoff.py OUT.txt
Output off for a time, then on at a voltage, page readings for 10 s. One line per switch-on, live."""
import sys, time, subprocess
out = open(sys.argv[1], 'w')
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
scpi('CURR 0.1')
for off, v in ((60, 2), (60, 6.5), (25, 2), (60, 12)):
    scpi('OUTP OFF'); scpi('VOLT %g' % v); time.sleep(off)
    scpi('OUTP ON'); t = time.time(); time.sleep(10.3)
    w = [rows(t + a, t + b) for a, b in ((0.3, 1), (1, 2), (2, 4), (4, 7), (7, 10))]
    say('off %2d s, on at %4.1f V: ' % (off, v) + ' | '.join('%s %5.0f' % (n, sum(x) / len(x) if x else float('nan')) for n, x in zip(('0.3-1 s', '1-2 s', '2-4 s', '4-7 s', '7-10 s'), w)) + ' nA')
scpi('OUTP OFF'); scpi('VOLT 0'); say('end ' + scpi('SYST:FAUL?') + ' ' + time.strftime('%H:%M:%S'))
