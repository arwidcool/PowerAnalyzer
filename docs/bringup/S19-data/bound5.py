# bound3.py TEST.csv TRAIN.csv [TRAIN.csv ...]: joint fit (own draw by voltage + direct C dV/dt + absorption branches 3 ms..100 s)
# on the train records, scored on the test record. Rows used: LOW range, not clipped, OUT+ at rest (4 mV in 40 ms).
import sys, numpy as np
from numpy.lib.stride_tricks import sliding_window_view as sw
from scipy.signal import lfilter
TAU = [0.003, 0.0065, 0.014, 0.03, 0.065, 0.14, 0.3, 0.65, 1.4, 3.0, 6.5, 14.0, 30.0, 100.0]
def load(p):
    d = np.genfromtxt(p, delimiter=',', skip_header=1)
    v, rng, raw, lo, hi, bad = d[:,1]/1000.0, d[:,2], d[:,4], d[:,5], d[:,6], d[:,10]
    for i in range(1, len(v)):
        if not np.isfinite(v[i]): v[i] = v[i-1]
    w = sw(np.pad(v, 20, mode='edge'), 41); still = (w.max(1) - w.min(1)) < 0.004
    k = np.arange(41) - 20.0; slope = (w * k).sum(1) / (k * k).sum() * 1000.0          # V/s, straight line over 41 ms
    since = np.zeros(len(v)); c = 0.0
    for i in range(len(v)):
        c = 0.0 if not still[i] else c + 0.001
        since[i] = c
    ok = (rng == 0) & (bad == 0) & np.isfinite(raw) & (lo > -11500) & (hi < 380000) & (v > 0.25) & ((v < 3.1) | (v > 3.7)) & still & (since > 0.005)
    br = []
    for tau in TAU:
        a = 1 - np.exp(-0.001 / tau); b = lfilter([a], [1, -(1 - a)], v, zi=[v[0] * (1 - a)])[0]; br.append(v - b)
    def bank(u):
        o = []
        for tau in TAU:
            a = 1 - np.exp(-0.001 / tau); o.append(u - lfilter([a], [1, -(1 - a)], u, zi=[u[0] * (1 - a)])[0])
        return np.column_stack(o)
    ind = ((rng != 0) | (hi >= 380000)).astype(float); neg = (lo <= -11500).astype(float)
    def lp(u):
        return np.column_stack([lfilter([1 - np.exp(-0.001 / t)], [1, -np.exp(-0.001 / t)], u) for t in TAU[:11]])
    return dict(rp=lp(ind), rn=lp(neg), v=v, raw=np.nan_to_num(raw), ok=ok, since=since, slope=slope, br=np.column_stack(br), b2=bank(v * v / 10.0), bs=bank(np.sqrt(np.maximum(v, 0))), bl=bank(np.minimum(v, 3.29)))
def design(R, nrec, irec, form):
    v = R['v']; k = np.arange(0, 16.5, 1.0); cols = [np.clip(1 - np.abs(v[:, None] - k[None, :]), 0, 1), (v > 3.29).astype(float)[:, None]]
    rec = np.zeros((len(v), nrec)); rec[:, irec] = 1; cols.append(rec[:, 2:])                   # zero drift between records
    if form >= 1: cols += [R['slope'][:, None], (R['slope'] * v)[:, None]]
    if form >= 2: cols.append(R['br'])
    if form in (3, 6): cols.append(np.maximum(R['br'], 0))
    if form in (4, 6): cols.append(R['rp'])
    if form in (5, 6): cols.append(R['rn'])
    return np.hstack(cols)
recs = [load(p) for p in sys.argv[1:]]; T = recs[0]
WIN = ((0.005, 0.03), (0.03, 0.1), (0.1, 0.3), (0.3, 1.0), (1.0, 3.0), (3.0, 99.0))
def line(name, R, r):
    out = []
    for lo, hi in WIN:
        k = np.flatnonzero(R['ok'] & (R['since'] >= lo) & (R['since'] < hi))
        if len(k) < 100: out.append('     n/a    '); continue
        g = r[k][:len(k)//100*100].reshape(-1, 100).mean(1); out.append('%5.0f/%6.0f' % (np.sqrt((g*g).mean()), np.abs(g).max()))
    print('%-34s %s' % (name, '  '.join(out)), flush=True)
print('%-34s %s' % ('rms/worst nA, means of 100 rows:', '  5-30 ms     30-100 ms    0.1-0.3 s    0.3-1 s      1-3 s      over 3 s'))
for form, name in ((0, 'own draw only'), (1, '+ C dV/dt'), (2, '+ 14 branches'), (3, '+ own weights after a rise'), (4, '+ recovery after MID/HIGH'), (5, '+ recovery after low clip'), (6, '+ all three')):
    X = np.vstack([design(R, len(recs), i, form)[R['ok']] for i, R in enumerate(recs) if i > 0]); y = np.concatenate([R['raw'][R['ok']] for R in recs[1:]])
    Xt = design(T, len(recs), 0, form); sc = np.abs(X).max(0) + 1e-12; G = (X / sc).T @ (X / sc)
    w = np.linalg.solve(G + 1e-7 * np.trace(G) / len(G) * np.eye(len(G)), (X / sc).T @ y) / sc
    rt = T['raw'] - Xt @ w; rt -= np.median(rt[T['ok'] & (T['since'] > 3.0)])      # the test record's own zero, from its rows at rest over 3 s
    for i, R in enumerate(recs[1:], 1): line(name + ', train %d' % i, R, R['raw'] - design(R, len(recs), i, form) @ w)
    line(name + ', TEST', T, rt)
print('rows ok: test %d, train %s' % (T['ok'].sum(), [int(R['ok'].sum()) for R in recs[1:]]))
