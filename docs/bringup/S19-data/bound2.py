# bound2.py TRAIN.csv TEST.csv: how well can a linear branch model of the output capacitor do on records it was not fitted on?
# raw = static(V) + sum_k w_k d/dt branch_k ; static(V) = piecewise linear, knots 0.5 V, own offset above 3.29 V, taken from
# rows at rest for over 2 s in both records (the zero table's job). Branch weights from TRAIN rest rows only. Light glue.
import sys, numpy as np
from numpy.lib.stride_tricks import sliding_window_view as sw
def load(p):
    d = np.genfromtxt(p, delimiter=',', skip_header=1)
    t, v, rng, raw, bad = d[:,0]/1000.0, d[:,1]/1000.0, d[:,2], d[:,4], d[:,10]
    for i in range(1, len(v)):
        if not np.isfinite(v[i]): v[i] = v[i-1]
    w = sw(np.pad(v, 20, mode='edge'), 41); still = (w.max(1) - w.min(1)) < 0.004
    since = np.zeros(len(t)); c = 0.0
    for i in range(len(t)):
        c = 0.0 if not still[i] else c + 0.001
        since[i] = c
    ok = (rng == 0) & (bad == 0) & (v > 0.25) & np.isfinite(raw) & (np.abs(raw) < 400000) & ((v < 3.1) | (v > 3.7)) & still & (since > 0.005)
    return dict(t=t, v=v, raw=raw, ok=ok, since=since)
def stat(v):
    k = np.arange(0, 16.5, 1.0); cols = [np.clip(1 - np.abs(v[:, None] - k[None, :]) / 1.0, 0, 1), (v > 3.29).astype(float)[:, None]]
    return np.hstack(cols)
def branches(R, taus, mode):
    v, t = R['v'], R['t']; cols = []
    for tau in taus:
        b = np.empty(len(v)); b[0] = v[0]; a = 1 - np.exp(-0.001 / tau)
        for i in range(1, len(v)): b[i] = b[i-1] + (v[i] - b[i-1]) * a
        db = np.gradient(b, t)
        if mode == 'updown': cols += [np.where(db > 0, db, 0), np.where(db < 0, db, 0)]
        elif mode == 'vscale': cols += [db, db * b]          # weight that changes with the branch's own voltage
        else: cols.append(db)
    return np.column_stack(cols)
A, B = load(sys.argv[1]), load(sys.argv[2])
S = np.vstack([stat(A['v']), stat(B['v'])]); y = np.concatenate([A['raw'], B['raw']])
m = np.concatenate([A['ok'] & (A['since'] > 1.2), B['ok'] & (B['since'] > 1.2)])
G = S[m].T @ S[m]; ws = np.linalg.solve(G + 1e-4 * np.trace(G) / len(G) * np.eye(len(G)), S[m].T @ y[m])
print('rows per knot:', (S[m] > 0.5).sum(0).tolist(), flush=True)
for R in (A, B): R['r0'] = R['raw'] - stat(R['v']) @ ws
print('static fitted on %d rows at rest over 2 s; residual there rms %.0f nA' % (m.sum(), np.sqrt(((y[m] - S[m] @ ws) ** 2).mean())), flush=True)
WIN = ((0.005, 0.03), (0.03, 0.1), (0.1, 0.3), (0.3, 1.0), (1.0, 3.0))
def line(name, R, r):
    out = []
    for lo, hi in WIN:
        k = np.flatnonzero(R['ok'] & (R['since'] >= lo) & (R['since'] < hi))
        if len(k) < 40: out.append('      n/a     '); continue
        g = r[k][:len(k)//20*20].reshape(-1, 20).mean(1); out.append('%6.0f/%6.0f' % (np.sqrt((g*g).mean()), np.abs(g).max()))
    print('%-40s %s' % (name, '  '.join(out)), flush=True)
print('%-40s %s' % ('rms/worst nA of 20 ms means, after a move:', '   5-30 ms      30-100 ms     100-300 ms    0.3-1 s       1-3 s'))
line('no model, TRAIN', A, A['r0']); line('no model, TEST', B, B['r0'])
T8 = [0.002, 0.006, 0.02, 0.06, 0.2, 0.6, 2.0, 6.0]; T12 = [0.002, 0.005, 0.012, 0.03, 0.07, 0.15, 0.35, 0.8, 2.0, 5.0, 12.0, 30.0]
for name, taus, mode in (('8 branches', T8, 'sym'), ('8 branches, up/down weights', T8, 'updown'), ('8 branches, weight x voltage', T8, 'vscale'), ('12 branches', T12, 'sym'), ('12 branches, weight x voltage', T12, 'vscale')):
    XA, XB = branches(A, taus, mode), branches(B, taus, mode); sc = np.abs(XA[A['ok']]).max(0) + 1e-12
    w, *_ = np.linalg.lstsq(XA[A['ok']] / sc, A['r0'][A['ok']], rcond=1e-6)
    line(name + ', TRAIN', A, A['r0'] - (XA / sc) @ w); line(name + ', TEST', B, B['r0'] - (XB / sc) @ w)
