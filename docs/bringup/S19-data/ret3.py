# ret3.py MODEL_SUFFIX REC...: raw reading less the firmware model's own current (capraw dump), stop end level taken off,
# rms / worst over stops of the window means by ms after LOW came back. Stops of 0.4 s and more, landing above 1.2 V.
import sys, os, numpy as np
suf = sys.argv[1]; av = sys.argv[2:]; sys.argv = [sys.argv[0], 'x']
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0])
WIN = ((2, 5), (5, 15), (15, 30), (30, 60), (60, 100), (100, 200), (200, 400), (400, 800))
for p in av:
    R = load(p); d = np.genfromtxt(p, delimiter=',', skip_header=1); rng, lo, hi = d[:, 2], d[:, 5], d[:, 6]
    m = np.genfromtxt(p.replace('.ms.csv', suf), delimiter=','); y = R['raw'] - m[:, 1]; v = R['v']; s = R['since']
    sl = np.abs(np.convolve(np.gradient(v), np.ones(5) / 5, mode='same')) * 1000
    sat = (rng != 0) | (lo <= -11500) | (hi >= 380000) | ~np.isfinite(d[:, 4])
    good = ~sat & (v > 1.2) & ((v < 3.1) | (v > 3.7)) & (sl < 0.4)
    ends = np.append(np.flatnonzero((s[:-1] > 0) & (s[1:] == 0)), len(s) - 1); pe = 0; acc = [[] for _ in WIN]
    for e in ends:
        n = int(round(s[e] * 1000)); a = e - n + 1
        if n >= 400:
            ref = np.arange(e - 99, e + 1); ref = ref[good[ref]]
            b = max(pe, a - 400); k = np.flatnonzero(sat[b:a + 300]); t0 = b + k[-1] + 1 if len(k) else a
            if len(ref) >= 50:
                for j, (w0, w1) in enumerate(WIN):
                    i = np.arange(t0 + w0, min(t0 + w1, e - 99)); i = i[good[i]]
                    if len(i) >= 3: acc[j].append(y[i].mean() - y[ref].mean())
        pe = e
    print('%-14s %s' % (os.path.basename(p)[4:-11], '  '.join('%5.0f/%6.0f' % (np.sqrt(np.mean(np.square(g))), np.max(np.abs(g))) if g else '    n/a     ' for g in acc)), flush=True)
