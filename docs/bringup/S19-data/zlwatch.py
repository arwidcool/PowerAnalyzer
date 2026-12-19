"""zlwatch.py OUT.txt: the live zero with the relay open, output on. 1 V 150 s, 5 V 60 s, 1 V 60 s; a line every 5 s:
time, set V, live low nA, hidden reading (cal dead 1) mean of the last 5 s from the page spool."""
import sys, time, socket
out = sys.argv[1]; sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch as k
SP = 'D:/pio-build/tmp/spool/readings.log'
def sq(c, ans=False):
    s = socket.create_connection(('192.168.0.104', 5025), 3); s.sendall((c + '\n').encode())
    r = s.recv(200).decode().strip() if ans else ''; s.close(); return r
f = open(out, 'w', encoding='utf-8')
def P(t):
    print(t, flush=True); f.write(t + '\n'); f.flush()
def zl():
    for l in k.cout('cal show zl', 0.8):
        if 'live low' in l: return l[l.find('live low') + 9:].split()[0]
    return '?'
flt = sq('SYST:FAUL?', True); P('fault before: ' + flt)
if not flt.startswith('0'): sys.exit(1)
sq('CURR 0.1'); sq('VOLT 1'); sq('OUTP ON'); k.cout('k1 0', 0.4); k.cout('cal dead 1', 0.4)
sp = open(SP, 'rb'); sp.seek(0, 2); t0 = time.time()
for v, secs in ((1, 150), (5, 60), (1, 60)):
    sq('VOLT %d' % v); te = time.time() + secs
    while time.time() < te:
        time.sleep(4.0); a = []
        for l in sp.read().decode(errors='replace').split('\n'):
            p = l.split()
            if len(p) == 3 and p[1] != 'E':
                try: a.append(float(p[2]))
                except ValueError: pass
        P('%6.1f s  %2d V  live %5s nA  hidden mean %7.1f nA (%d)' % (time.time() - t0, v, zl(), sum(a) / len(a) if a else 0, len(a)))
k.cout('cal dead 0', 0.4); sq('OUTP OFF'); sq('VOLT 0')
P('fault after: ' + sq('SYST:FAUL?', True) + '  ' + time.strftime('%H:%M:%S'))
