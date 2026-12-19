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
    return dict(v=v, raw=np.nan_to_num(raw), ok=ok, since=since, slope=slope, br=np.column_stack(br))
def design(R, nrec, irec, form):
    v = R['v']; k = np.arange(0, 16.5, 1.0); cols = [np.clip(1 - np.abs(v[:, None] - k[None, :]), 0, 1), (v > 3.29).astype(float)[:, None]]
    rec = np.zeros((len(v), nrec)); rec[:, irec] = 1; cols.append(rec[:, 2:])                   # zero drift between records
    if form >= 1: cols += [R['slope'][:, None], (R['slope'] * v)[:, None]]
    if form >= 2: cols.append(R['br'])
    if form >= 3: cols.append(R['br'] * v[:, None])
    if form >= 4: cols.append(R['br'] * (v[:, None] < 3.29))
    return np.hstack(cols)
recs = [None] + [load(p) for p in sys.argv[1:]]
def des(R, i):
    v = R['v']; k = np.arange(0, 16.5, 1.0); rec = np.zeros((len(v), len(recs))); rec[:, i] = 1
    return np.hstack([np.clip(1 - np.abs(v[:, None] - k[None, :]), 0, 1), (v > 3.29).astype(float)[:, None], rec[:, 2:], R['br']])
X = np.vstack([des(R, i)[R['ok']] for i, R in enumerate(recs) if i > 0]); y = np.concatenate([R['raw'][R['ok']] for R in recs[1:]])
sc = np.abs(X).max(0) + 1e-12; G = (X / sc).T @ (X / sc); w = np.linalg.solve(G + 1e-6 * np.trace(G) / len(G) * np.eye(len(G)), (X / sc).T @ y) / sc
print('rows', len(y), 'residual rms nA', round(float(np.sqrt(((y - X @ w) ** 2).mean()))))
print('tau s      :', ' '.join('%g' % t for t in TAU)); print('nA per V   :', ' '.join('%.1f' % x for x in w[-len(TAU):]))
print('nA per mV x 1000 (integers):', ','.join('%d' % round(x) for x in w[-len(TAU):]))
