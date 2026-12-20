# bound19.py TEST TRAIN...: plain branch weights fitted and scored with each stop's own end level taken off (no zero table needed).
# rows: stops of 0.4 s and more, 5 ms after OUT+ came to rest up to 100 ms before the stop ends; reference = last 100 ms of the stop.
import sys, os, numpy as np
av = sys.argv[1:]; sys.argv = [sys.argv[0], 'x']
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0])
K = [int(x) for x in os.environ.get('K', '2,3,4,5').split(',')]; WB = np.array([0, 0, 19482, 6460, 12668, -1818, 0, 0, 0.0])
WIN = ((5, 15), (15, 30), (30, 60), (60, 100), (100, 200), (200, 400))
def rows(R):
    s = R['since']; ok = R['ok']; y0 = R['raw'] - R['slow']; out = []
    ends = np.flatnonzero((s[:-1] > 0) & (s[1:] == 0)); ends = np.append(ends, len(s) - 1)
    for e in ends:
        n = int(round(s[e] * 1000));
        if n < 400: continue
        a = e - n + 1; ref = np.arange(e - 99, e + 1); ref = ref[ok[ref]]
        if len(ref) < 50: continue
        idx = np.arange(a + 5, e - 99); idx = idx[ok[idx]]
        if len(idx) < 50: continue
        out.append((idx - a, y0[idx] - y0[ref].mean(), R['br'][idx] - R['br'][ref].mean(0)))
    return out
def score(name, st, w):
    o = []
    for lo, hi in WIN:
        g = [ (y - b @ w)[(t >= lo) & (t < hi)] for t, y, b in st]; g = [x.mean() for x in g if len(x) >= 5]
        o.append('%5.0f/%6.0f' % (np.sqrt(np.mean(np.square(g))), np.max(np.abs(g))) if g else '    n/a     ')
    print('%-26s %s' % (name, '  '.join(o)), flush=True)
T = rows(load(av[0])); TR = [x for p in av[1:] for x in rows(load(p))]
print('%s: %d stops, train %d stops; rms/worst nA of the per-stop window means at 5-15, 15-30, 30-60, 60-100, 100-200, 200-400 ms' % (av[0][:12], len(T), len(TR)))
score('board weights', T, WB)
X = np.vstack([b[:, K] for t, y, b in TR]); Y = np.concatenate([y for t, y, b in TR]); wt = np.concatenate([1.0 / np.sqrt(len(y)) * np.ones(len(y)) for t, y, b in TR])
for lam in (1e-6, 1e-3):
    Xw = X * wt[:, None]; G = Xw.T @ Xw; w = np.zeros(9); w[K] = np.linalg.solve(G + lam * np.trace(G) / len(K) * np.eye(len(K)), Xw.T @ (Y * wt))
    score('fitted, ridge %g' % lam, T, w); print('   weights:', ','.join('%d' % round(x) for x in w))
