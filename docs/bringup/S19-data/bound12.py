# bound9.py TEST.csv TRAIN.csv [...]  |  bound9.py all A.csv B.csv ...: weights of the firmware's plain branches (CapLogic kLin),
# never negative, fitted on reading - slow part of the board model (capraw CAPRAW_DUMP), with the own-draw table free.
import sys, numpy as np
from numpy.lib.stride_tricks import sliding_window_view as sw
from scipy.signal import lfilter
from scipy.optimize import nnls
import os
MASK = np.array([1.0 if int(os.environ.get("FIRST", "0")) <= k < int(os.environ.get("NLIN", "9")) else 0.0 for k in range(9)])
TAU = [3000, 6500, 14000, 30000, 65000, 140000, 300000, 650000, 1400000]; PER = [1431656, 660764, 306783, 143166, 66076, 30678, 14317, 6608, 3068]
def coef(tau, per):
    sub, n = 1000, 1
    while sub > tau // 4 and n < 16: sub >>= 1; n <<= 1
    a = per * sub; f = (a - ((a * a) >> 33)) / 2.0**32; return 1 - (1 - f) ** n
def load(p):
    d = np.genfromtxt(p, delimiter=',', skip_header=1); m = np.genfromtxt(p.replace('.ms.csv', '.model.csv'), delimiter=',')
    v, rng, raw, lo, hi, bad = d[:,1]/1000.0, d[:,2], d[:,4], d[:,5], d[:,6], d[:,10]; assert len(m) == len(v)
    for i in range(1, len(v)):
        if not np.isfinite(v[i]): v[i] = v[i-1]
    w = sw(np.pad(v, 20, mode='edge'), 41); still = (w.max(1) - w.min(1)) < 0.004
    since = np.zeros(len(v)); c = 0.0
    for i in range(len(v)):
        c = 0.0 if not still[i] else c + 0.001
        since[i] = c
    ok = (rng == 0) & (bad == 0) & np.isfinite(raw) & (lo > -11500) & (hi < 380000) & (v > 0.25) & ((v < 3.1) | (v > 3.7)) & still & (since > 0.005)
    br = np.column_stack([v - lfilter([c], [1, -(1 - c)], v, zi=[v[0] * (1 - c)])[0] for c in (coef(t, q) for t, q in zip(TAU, PER))])
    return dict(v=v, raw=np.nan_to_num(raw), ok=ok, since=since, br=br, fw=m[:, 1].astype(float), slow=m[:, 2].astype(float))
def stat(R, nrec, irec):
    v = R['v']; k = np.arange(0, 16.5, 1.0); rec = np.zeros((len(v), nrec)); rec[:, irec] = 1
    return np.hstack([np.clip(1 - np.abs(v[:, None] - k[None, :]), 0, 1), (v > 3.29).astype(float)[:, None], rec[:, 2:]])
WIN = ((0.005, 0.03), (0.03, 0.1), (0.1, 0.3), (0.3, 1.0), (1.0, 3.0), (3.0, 99.0))
def line(name, R, r):
    out = []
    for lo, hi in WIN:
        k = np.flatnonzero(R['ok'] & (R['since'] >= lo) & (R['since'] < hi))
        if len(k) < 100: out.append('     n/a    '); continue
        g = r[k][:len(k)//100*100].reshape(-1, 100).mean(1); out.append('%5.0f/%6.0f' % (np.sqrt((g*g).mean()), np.abs(g).max()))
    print('%-28s %s' % (name, '  '.join(out)), flush=True)
def fit(tr, nrec, use_lin):
    S = np.vstack([stat(R, nrec, i)[R['ok']] for i, R in tr]); y = np.concatenate([(R['raw'] - (R['slow'] if use_lin else R['fw']))[R['ok']] for i, R in tr])
    if not use_lin:
        G = S.T @ S; return np.linalg.solve(G + 1e-6 * np.trace(G) / len(G) * np.eye(len(G)), S.T @ y), np.zeros(len(TAU))
    Bm = np.vstack([R["br"][R["ok"]] * MASK for i, R in tr]); X = np.hstack([S, -S, Bm]); sc = np.abs(X).max(0) + 1e-12; Xs = X / sc
    G = Xs.T @ Xs + 1e-9 * np.eye(X.shape[1]) * np.trace(Xs.T @ Xs) / X.shape[1]; w = np.linalg.solve(Xs.T @ Xs + 1e-6 * np.eye(X.shape[1]) * np.trace(Xs.T @ Xs) / X.shape[1], Xs.T @ y) / sc
    ns = S.shape[1]; return w[:ns] - w[ns:2*ns], w[2*ns:]
all_ = sys.argv[1] == 'all'; recs = ([None] if all_ else []) + [load(p) for p in sys.argv[(2 if all_ else 1):]]
if all_:
    ws, wl = fit(list(enumerate(recs))[1:], len(recs), True)
    print('weights nA/V:', ','.join('%d' % round(x) for x in wl)); print('uF each    :', ' '.join('%.2f' % (x * t / 1e9) for x, t in zip(wl, TAU)))
    for i, R in list(enumerate(recs))[1:]: line('record %d, plain branches' % i, R, R['raw'] - R['slow'] - stat(R, len(recs), i) @ ws - R['br'] @ wl)
else:
    T = recs[0]; tr = [(i, R) for i, R in enumerate(recs) if i > 0]; n = len(recs)
    print('%-28s %s' % ('rms/worst nA, 100-row means:', '  5-30 ms     30-100 ms    0.1-0.3 s    0.3-1 s      1-3 s      over 3 s'))
    for use, name in ((False, 'board model'), (True, 'slow part + plain branches')):
        ws, wl = fit(tr, n, use); r = T['raw'] - (T['slow'] + T['br'] @ wl if use else T['fw']) - stat(T, n, 0) @ ws; r -= np.median(r[T['ok'] & (T['since'] > 3.0)])
        line(name, T, r)
        if use: print('weights nA/V:', ','.join('%d' % round(x) for x in wl))
