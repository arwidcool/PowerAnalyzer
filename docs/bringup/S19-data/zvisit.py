"""Level after each 0 V visit, from the page log. zvisit.py SECONDS_BACK
Mean of the readings at 5.090 V in windows after each return, for the test that ended within SECONDS_BACK."""
import sys, time
back = float(sys.argv[1]); now = time.time(); rows = []
with open('D:/pio-build/tmp/spool/readings.log', 'rb') as f:
    f.seek(0, 2); f.seek(max(0, f.tell() - 200000))
    for ln in f.read().decode('ascii', 'ignore').splitlines()[1:]:
        p = ln.split()
        if len(p) == 3 and p[1] != 'E':
            try:
                t = float(p[0])
                if t > now - back and abs(float(p[1]) - 5.09) < 0.003: rows.append((t, float(p[2])))
            except ValueError: pass
g = []; cur = rows[:1]
for a, b in zip(rows, rows[1:]):
    if b[0] - a[0] > 1.0: g.append(cur); cur = []
    cur.append(b)
g.append(cur)
for r in g:
    if len(r) < 30: continue
    t0 = r[0][0]
    def m(a, b):
        v = [x[1] for x in r if a <= x[0] - t0 < b]; return sum(v) / len(v) if v else float('nan')
    print('rest %4.1f s: 0-1 s %5.0f | 1-3 s %5.0f | 3-6 s %5.0f | 6-10 s %5.0f | 10-14 s %5.0f nA' % (r[-1][0] - t0, m(0, 1), m(1, 3), m(3, 6), m(6, 10), m(10, 14)), flush=True)
