# bound14.py TEST TRAIN...: does a voltage-dependent weight help? plain branches 14-140 ms on OUT+ (as the firmware), plus the
# same branches on OUT+^2/10 (weight growing or falling with voltage), plus up/down split. Trained on TRAIN, scored on TEST raw.
import sys, os, numpy as np
from scipy.signal import lfilter
av = sys.argv[1:]; sys.argv = [sys.argv[0], 'x']
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0])
K = [2, 3, 4, 5]
def feats(R, mode):
    v = R['v']; B = [R['br'][:, K]]
    if mode >= 1:
        x = v * v / 10.0
        B.append(np.column_stack([x - lfilter([c], [1, -(1 - c)], x, zi=[x[0] * (1 - c)])[0] for c in (coef(TAU[k], PER[k]) for k in K)]))
    if mode >= 2:
        b = R['br'][:, K]; B.append(np.maximum(b, 0))
    if mode == 3:
        b = R['br'][:, K]; B = [b, b * np.abs(b)]
    if mode == 4:
        b = R['br'][:, K]; B = [b, b * np.abs(b), b * np.sqrt(np.abs(b))]
    return np.hstack(B)
recs = [load(p) for p in av]; T, tr = recs[0], recs[1:]
print('%-28s %s' % ('rms/worst nA, 100-row means:', '  5-30 ms     30-100 ms    0.1-0.3 s    0.3-1 s      1-3 s      over 3 s'), flush=True)
for mode, name in ((0, 'plain 14-140 ms'), (3, '+ lag x |lag|'), (4, '+ lag x |lag| + lag x sqrt')):
    X = []; y = []
    for i, R in enumerate(tr):
        S = np.zeros((int(R['ok'].sum()), 18 * len(tr))); S[:, 18*i:18*i+18] = stat(R, 2, 0)[R['ok']][:, :18]
        X.append(np.hstack([feats(R, mode)[R['ok']], S])); y.append((R['raw'] - R['slow'])[R['ok']])
    X = np.vstack(X); y = np.concatenate(y); sc = np.abs(X).max(0) + 1e-12; Xs = X / sc
    G = Xs.T @ Xs; w = np.linalg.solve(G + 1e-6 * np.trace(G) / len(G) * np.eye(len(G)), Xs.T @ y) / sc
    nf = feats(T, mode).shape[1]; wl = w[:nf]
    yt = T['raw'] - T['slow'] - feats(T, mode) @ wl; S = stat(T, 2, 0)[:, :18]; ok = T['ok']; G = S[ok].T @ S[ok]
    r = yt - S @ np.linalg.solve(G + 1e-6 * np.trace(G) / len(G) * np.eye(len(G)), S[ok].T @ yt[ok])
    line(name, T, r); print('   weights:', ','.join('%d' % round(x) for x in wl), flush=True)
