"""zsweep.py OUT.txt SECONDS: fast setpoint sweeps like a hand on the page slider (a new setpoint every 0.11 s,
0.1 to 1.3 V apart, 0.3 to 15.2 V, rests now and then, some rests at 3.30 V). Relay closed, nothing on the posts.
Readings from the page spool. Prints every reading over 200 nA as it comes, then the counts."""
import sys, time, random, socket
import rawgate; rawgate.check()
out = sys.argv[1]; secs = float(sys.argv[2]); SP = 'D:/pio-build/tmp/spool/readings.log'
def sq(c, ans=False):
    s = socket.create_connection((__import__('os').environ.get('PA_IP','192.168.0.104'), 5025), 3); s.sendall((c + '\n').encode())
    r = s.recv(200).decode().strip() if ans else ''; s.close(); return r
f = open(out, 'w', encoding='utf-8')
def P(t):
    print(t, flush=True); f.write(t + '\n'); f.flush()
random.seed(7)
flt = sq('SYST:FAUL?', True); P('fault before: ' + flt)
if not flt.startswith('0'): sys.exit(1)
sq('CURR 0.1'); sq('VOLT 5'); sq('OUTP ON'); time.sleep(4)
sp = open(SP, 'rb'); sp.seek(0, 2)
v = 5.0; d = 1; t0 = time.time(); n = big = huge = 0; worst = 0.0; rest = 0; last = ''
while time.time() - t0 < secs:
    if rest > 0: rest -= 1
    else:
        v += d * random.uniform(0.1, 1.3)
        if v > 15.2: v, d = 15.2, -1
        if v < 0.3: v, d = 0.3, 1
        if random.random() < 0.04: d = -d
        if abs(v - 3.3) < 0.4 and random.random() < 0.5: v = 3.3
        if random.random() < 0.06: rest = random.randint(5, 30)
        sq('VOLT %.3f' % v)
    time.sleep(0.11)
    for l in sp.read().decode(errors='replace').split('\n'):
        p = l.split()
        if len(p) == 3 and p[1] != 'E':
            try: na = float(p[2]); vv = float(p[1])
            except ValueError: continue
            n += 1; a = abs(na)
            if a > worst: worst = a
            if a > 200:
                big += 1; huge += a > 1500
                P('%6.1f s  %7.3f V (set %6.3f)  %9.0f nA' % (time.time() - t0, vv, v, na))
sq('OUTP OFF'); sq('VOLT 0')
P('readings %d, over 200 nA: %d, over 1.5 uA: %d, worst %.0f nA' % (n, big, huge, worst))
P('fault after: ' + sq('SYST:FAUL?', True) + '  ' + time.strftime('%H:%M:%S'))
