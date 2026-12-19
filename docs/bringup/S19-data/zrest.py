"""Offset at rest per voltage, relay closed, nothing on the posts. zrest.py OUT.txt [HOLD_S]
Sets each voltage over SCPI, waits, and takes the mean of the page readings in the last 8 s. One line per voltage, live."""
import sys, time, socket
out = open(sys.argv[1], 'w'); hold = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0
SPOOL = 'D:/pio-build/tmp/spool/readings.log'
def say(s):
    print(s, flush=True); out.write(s + '\n'); out.flush()
def scpi(c, q=False):
    s = socket.create_connection(('192.168.0.104', 5025), 3); s.sendall((c + '\n').encode()); r = ''
    if q:
        s.settimeout(3); r = s.recv(200).decode().strip()
    s.close(); return r
def rows(t0, t1):
    v = []
    with open(SPOOL, 'rb') as f:
        f.seek(0, 2); f.seek(max(0, f.tell() - 60000))
        for ln in f.read().decode('ascii', 'ignore').splitlines()[1:]:
            p = ln.split()
            if len(p) == 3 and p[1] != 'E':
                try:
                    t = float(p[0])
                    if t0 <= t <= t1: v.append(float(p[2]))
                except ValueError: pass
    return v
f = scpi('SYST:FAUL?', True); say('fault before: ' + f)
if not f.startswith('0'): sys.exit(1)
scpi('CURR 0.1'); scpi('VOLT 1'); scpi('OUTP ON'); time.sleep(3)
for v in (1, 2, 3, 4, 5, 7, 9, 11, 13, 15, 9, 5, 1):
    scpi('VOLT %g' % v); time.sleep(hold); t = time.time(); a = rows(t - 8, t)
    if a:
        m = sum(a) / len(a); say('%5.1f V  mean %7.1f nA  min %6.0f max %6.0f  n %d' % (v, m, min(a), max(a), len(a)))
    else: say('%5.1f V  no readings' % v)
say('fault after: ' + scpi('SYST:FAUL?', True) + '  ' + time.strftime('%H:%M:%S'))
