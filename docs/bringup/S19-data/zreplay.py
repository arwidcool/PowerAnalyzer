"""zreplay.py SEQ.txt OUT.txt: replay a recorded page session (lines 't CMD ARG', from the page spool) over SCPI with
its own timing, relay closed, and score the 0.1 s readings of the page spool. The regression test for sweeps:
run before and after every change to the step tracker or the soak model."""
import sys, time, socket
import rawgate; rawgate.check()
seq = [l.split() for l in open(sys.argv[1]) if l.strip()]
SP = 'D:/pio-build/tmp/spool/readings.log'
s = socket.create_connection((__import__('os').environ.get('PA_IP','192.168.0.104'), 5025), 3)
def sq(c, ans=False):
    s.sendall((c + '\n').encode())
    return s.recv(200).decode().strip() if ans else ''
f = open(sys.argv[2], 'w', encoding='utf-8')
def P(t):
    print(t, flush=True); f.write(t + '\n'); f.flush()
flt = sq('SYST:FAUL?', True); P('fault before: ' + flt)
if not flt.startswith('0'): sys.exit(1)
sq('CURR 0.1'); sq('VOLT 0'); sq('OUTP ON'); time.sleep(3.0)
sp = open(SP, 'rb'); sp.seek(0, 2); t0 = time.time(); n = big = huge = 0; worst = 0.0; i = 0; buf = ''
end = float(seq[-1][0]) + 12.0
while time.time() - t0 < end:
    now = time.time() - t0
    while i < len(seq) and float(seq[i][0]) <= now:
        sq(' '.join(seq[i][1:])); i += 1
    buf += sp.read().decode(errors='replace'); ls = buf.split('\n'); buf = ls.pop()
    for l in ls:
        p = l.split()
        if len(p) != 3 or p[1] == 'E': continue
        v, na = float(p[1]), float(p[2]); n += 1; a = abs(na)
        big += a > 200; huge += a > 1500
        if a > abs(worst): worst = na
        if a > 200: P('%6.1f s  %7.3f V  %8.0f nA' % (float(p[0]) - t0, v, na))
    time.sleep(0.01)
sq('OUTP OFF'); sq('VOLT 0')
P('readings %d, over 200 nA: %d, over 1.5 uA: %d, worst %.0f nA' % (n, big, huge, worst))
P('fault after: ' + sq('SYST:FAUL?', True) + '  ' + time.strftime('%H:%M:%S'))
