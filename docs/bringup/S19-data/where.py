import sys, os, numpy as np
av = sys.argv[1:]; sys.argv = [sys.argv[0], 'x']
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0])
W = np.array([0,0,19482,6460,12668,-1818,0,0,0.0])
R = load(av[0]); S = stat(R, 2, 0)[:, :18]; ok = R['ok']; y = R['raw'] - R['slow'] - R['br'] @ W
G = S[ok].T @ S[ok]; r = y - S @ np.linalg.solve(G + 1e-6*np.trace(G)/len(G)*np.eye(len(G)), S[ok].T @ y[ok])
v = R['v']; since = R['since']
# segments at rest: start index where since crosses 0.005
st = np.flatnonzero((since[1:] >= 0.005) & (since[:-1] < 0.005)) + 1
rows = []
for a in st:
    b = a
    while b < len(v) and since[b] >= 0.005: b += 1
    if b - a < 60: continue
    pv = v[max(0, a - 60)]  # voltage before the move (roughly)
    k = np.arange(a + 25, min(b, a + 295)); k = k[ok[k]]
    if len(k) < 50: continue
    rows.append((pv, v[a + 30], r[k].mean(), np.abs(r[k[:100]].mean()) if len(k) >= 100 else 0, b - a))
rows = np.array(rows); print('segments', len(rows))
d = rows[:, 1] - rows[:, 0]
for name, m in (('up', d > 0.3), ('down', d < -0.3)):
    for lo, hi in ((0, 3.1), (3.7, 6), (6, 10), (10, 16)):
        k = m & (rows[:, 1] >= lo) & (rows[:, 1] < hi)
        if k.sum(): print('%-5s to %4.1f-%4.1f V: n %3d  mean of 30-300 ms residual %6.0f nA, rms %6.0f, worst %6.0f' % (name, lo, hi, k.sum(), rows[k, 2].mean(), np.sqrt((rows[k, 2]**2).mean()), np.abs(rows[k, 2]).max()))
for lo, hi in ((0.3, 2), (2, 5), (5, 9), (9, 16)):
    k = (np.abs(d) >= lo) & (np.abs(d) < hi)
    if k.sum(): print('step size %4.1f-%4.1f V: n %3d  rms %6.0f, mean up %6.0f, mean down %6.0f' % (lo, hi, k.sum(), np.sqrt((rows[k, 2]**2).mean()), rows[k & (d > 0), 2].mean() if (k & (d > 0)).any() else 0, rows[k & (d < 0), 2].mean() if (k & (d < 0)).any() else 0))
