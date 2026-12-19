# cross.py REC.ms.csv: raw reading less the board model after each stop begins, the stop's own level (0.9-1.2 s) taken off,
# mean over repeats of the same step. Steps found from OUT+ itself.
import sys, os, numpy as np, collections
av = sys.argv[1:]; sys.argv = [sys.argv[0], 'x']
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0])
W = np.array([float(x) for x in os.environ.get('W', '0,0,19482,6460,12668,-1818,0,0,0').split(',')])
p = av[0]; R = load(p); y = R['raw'] - R['slow'] - R['br'] @ W; v = R['v']; since = R['since']
d = np.genfromtxt(p, delimiter=',', skip_header=1); rng = d[:, 2]; lo = d[:, 5]
WIN = ((5, 15), (15, 30), (30, 60), (60, 100), (100, 200), (200, 400), (400, 800))
beg = np.flatnonzero((since[1:] > 0) & (since[:-1] == 0)) + 1
acc = collections.OrderedDict(); prev = None
for a in beg:
    b = a
    while b < len(v) and since[b] > 0: b += 1
    if b - a < 1250: prev = None if b - a < 300 else round(float(np.median(v[a + 100:b])), 1); continue
    to = round(float(np.median(v[a + 600:a + 1200])), 1)
    if prev is not None and abs(to - prev) > 0.05:
        base = np.median(y[a + 900:a + 1200]); row = []
        for w0, w1 in WIN:
            k = np.arange(a + w0, a + w1); k = k[(rng[k] == 0) & (lo[k] > -11500)]
            row.append(np.mean(y[k]) - base if len(k) > (w1 - w0) // 2 else np.nan)
        acc.setdefault((prev, to), []).append(row)
    prev = to
print('from > to   n | nA at ' + '  '.join('%4d-%-4d' % w for w in WIN) + ' ms after OUT+ came to rest  (spread at 30-60)')
for (a, b), rows in acc.items():
    r = np.array(rows); m = np.nanmean(r, 0)
    print('%4.1f > %4.1f %2d | ' % (a, b, len(rows)) + '  '.join('%9.0f' % x for x in m) + '      %6.0f' % np.nanstd(r[:, 2]), flush=True)
