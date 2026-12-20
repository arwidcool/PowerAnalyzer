# bound19.py TEST TRAIN...: plain branch weights fitted and scored with each stop's own end level taken off (no zero table needed).
# rows: stops of 0.4 s and more, 5 ms after OUT+ came to rest up to 100 ms before the stop ends; reference = last 100 ms of the stop.
import sys, os, numpy as np
av = sys.argv[1:]; sys.argv = [sys.argv[0], 'x']
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0])
K = [int(x) for x in os.environ.get('K', '2,3,4,5').split(',')]; WB = np.array([0, 0, 19482, 6460, 12668, -1818, 0, 0, 0.0])
WIN = ((2, 5), (5, 15), (15, 30), (30, 60), (60, 100), (100, 200), (200, 400))
MEM = float(os.environ.get('MEM', '0'))
def feat(R):
    b = R['br'][:, K]; v = R['v']; M = os.environ.get('MODE', '0'); F = [b]
    if '1' in M: F.append(b * np.abs(b))
    if '2' in M: F.append(np.column_stack([v * v - lfilter([c], [1, -(1 - c)], v * v, zi=[v[0] * v[0] * (1 - c)])[0] for c in (coef(TAU[k], PER[k]) for k in K)]))
    if '3' in M: F.append(b * np.sqrt(np.abs(b)))
    if '4' in M: F.append(b * v[:, None])
    if '5' in M or '6' in M:
        db = float(os.environ.get('DB', '0.02')); q = np.zeros(len(v)); T = v[0]; ex = v[0]; dr = 1.0; q0 = 0.0
        for i in range(len(v)):
            x = v[i]
            if (x - ex) * dr > 0: ex = x
            elif (ex - x) * dr > db: q0 = q0 + dr * (ex - T) ** 2; T = ex; dr = -dr; ex = x
            if MEM > 0:
                dT = (ex - T) * (0.001 / MEM); q0 += dr * ((ex - T) ** 2 - (ex - T - dT) ** 2); T += dT
            q[i] = q0 + dr * (ex - T) ** 2
        Q = np.column_stack([q - lfilter([c], [1, -(1 - c)], q, zi=[q[0] * (1 - c)])[0] for c in (coef(TAU[k], PER[k]) for k in K)]); F.append(Q)
        if '6' in M: F.append(Q * v[:, None])
    return np.hstack(F)
def rows(R, p):
    R = dict(R); F = feat(R); d = np.genfromtxt(p, delimiter=',', skip_header=1); rng, lo, hi = d[:, 2], d[:, 5], d[:, 6]
    s = R['since']; v = R['v']; y0 = R['raw'] - R['slow']; out = []
    sl = np.abs(np.convolve(np.gradient(v), np.ones(5) / 5, mode='same')) * 1000
    sat = (rng != 0) | (lo <= -11500) | (hi >= 380000) | ~np.isfinite(d[:, 4])
    good = ~sat & (v > 1.2) & ((v < 3.1) | (v > 3.7)) & (sl < 0.4) & (np.abs(R['slow']) < 30000)
    ends = np.append(np.flatnonzero((s[:-1] > 0) & (s[1:] == 0)), len(s) - 1); pe = 0
    for e in ends:
        n = int(round(s[e] * 1000)); a = e - n + 1
        if n >= 400:
            ref = np.arange(e - 99, e + 1); ref = ref[good[ref]]
            b = max(pe, a - 400); k = np.flatnonzero(sat[b:a + 300]); t0 = b + k[-1] + 1 if len(k) else a
            idx = np.arange(t0 + 2, e - 99); idx = idx[good[idx]]
            if len(ref) >= 50 and len(idx) >= 50: out.append((idx - t0, y0[idx] - y0[ref].mean(), F[idx] - F[ref].mean(0)))
        pe = e
    return out
def score(name, st, w):
    o = []
    for lo, hi in WIN:
        g = [ (y - b @ w)[(t >= lo) & (t < hi)] for t, y, b in st]; g = [x.mean() for x in g if len(x) >= 5]
        o.append('%5.0f/%6.0f' % (np.sqrt(np.mean(np.square(g))), np.max(np.abs(g))) if g else '    n/a     ')
    print('%-26s %s' % (name, '  '.join(o)), flush=True)
T = rows(load(av[0]), av[0]); TR = [x for p in av[1:] for x in rows(load(p), p)]
print('%s: %d stops, train %d stops; rms/worst nA of the per-stop window means by ms after LOW came back: 2-5, 5-15, 15-30, 30-60, 60-100, 100-200, 200-400 ms' % (av[0][:12], len(T), len(TR)))

X = np.vstack([b for t, y, b in TR]); NF = X.shape[1]; Y = np.concatenate([y for t, y, b in TR]); wt = np.concatenate([1.0 / np.sqrt(len(y)) * np.ones(len(y)) for t, y, b in TR])
if os.environ.get('WB'):
    wb = np.zeros(NF); wb[[K.index(k) for k in (2, 3, 4, 5)]] = [19482, 6460, 12668, -1818]; score('board weights', T, wb)
for lam in (1e-3,):
    Xw = X * wt[:, None]; G = Xw.T @ Xw; w = np.linalg.solve(G + lam * np.diag(np.diag(G)), Xw.T @ (Y * wt))
    score('mode %s ridge %g' % (os.environ.get('MODE', '0'), lam), T, w); print('   weights:', ','.join('%d' % round(x) for x in w))
