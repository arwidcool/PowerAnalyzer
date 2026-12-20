# ret.py REC: what the board model leaves, by time since LOW came back (last row not in LOW or clipped), stop end level taken off
import sys, os, numpy as np
av = sys.argv[1:]; sys.argv = [sys.argv[0], 'x']
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0])
W = np.array([0, 0, 19482, 6460, 12668, -1818, 0, 0, 0.0])
R = load(av[0]); d = np.genfromtxt(av[0], delimiter=',', skip_header=1); rng, lo, hi = d[:, 2], d[:, 5], d[:, 6]
y = R['raw'] - R['slow'] - R['br'] @ W; v = R['v']; s = R['since']; ok = R['ok']; sat = (rng != 0) | (lo <= -11500) | (hi >= 380000)
ends = np.append(np.flatnonzero((s[:-1] > 0) & (s[1:] == 0)), len(s) - 1); pe = 0
print(' from >  to    len ms  sat ms  rest-after-LOW ms | nA at ms after LOW came back: 2 5 10 20 40 80 160 320')
for e in ends:
    n = int(round(s[e] * 1000)); a = e - n + 1
    if n >= 400 and v[e] > 0.25 and not (3.1 < v[e] < 3.7):
        ref = np.arange(e - 99, e + 1); ref = ref[ok[ref]]
        b = max(pe, a - 400); k = np.flatnonzero(sat[b:a + 300]); nsat = len(k); t0 = b + k[-1] + 1 if nsat else a
        if len(ref) >= 50:
            o = []
            for t in (2, 5, 10, 20, 40, 80, 160, 320):
                i = np.arange(t0 + t, t0 + t + max(2, t // 2)); i = i[(i < e - 100) & ~sat[i] & np.isfinite(R['raw'][i])]
                o.append('%7.0f' % (y[i].mean() - y[ref].mean()) if len(i) else '    n/a')
            print('%5.2f > %5.2f %6d %6d %6d | %s' % (v[max(pe, a - 60)], v[e], n, nsat, t0 - a, ' '.join(o)), flush=True)
    pe = e
