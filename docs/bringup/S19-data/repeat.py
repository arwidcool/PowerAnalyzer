# repeat.py CSV: how well does the raw LOW reading repeat after identical voltage steps? (limit of any software correction)
import sys, numpy as np
d = np.genfromtxt(sys.argv[1], delimiter=',', skip_header=1)
v, rng, raw, bad = d[:,1]/1000.0, d[:,2], d[:,4], d[:,10]
for i in range(1, len(v)):
    if not np.isfinite(v[i]): v[i] = v[i-1]
# steps: OUT+ moves over 1 V inside 40 ms
mv = np.abs(v[40:] - v[:-40]) > 1.0; idx = []; i = 0
while i < len(mv):
    if mv[i]:
        a, b = v[max(i-5, 0)], v[min(i+400, len(v)-1)]; mid = (a + b) / 2; j = i
        while j < len(v)-1 and (v[j] - mid) * (a - mid) > 0: j += 1
        idx.append((j, round(a), round(b))); i += 500
    else: i += 1
WIN = ((5, 30), (30, 100), (100, 300), (300, 1000), (1000, 2800))
print('steps found', len(idx), flush=True)
for key in sorted(set((a, b) for _, a, b in idx)):
    js = [j for j, a, b in idx if (a, b) == key][3:]
    if len(js) < 3: continue
    R = np.array([raw[j-50:j+2850] for j in js]); V = np.array([v[j-50:j+2850] for j in js]); G = np.array([rng[j-50:j+2850] for j in js]); Bd = np.array([bad[j-50:j+2850] for j in js])
    R = R - R[:, 2700:2850].mean(1, keepdims=True) + R[:, 2700:2850].mean()      # each repeat against its own end value: drift of the zero taken out
    print('%d -> %d V, %d repeats (first 3 left out)' % (key[0], key[1], len(js)), flush=True)
    for lo, hi in WIN:
        a, b = lo + 50, hi + 50; n = (b - a) // 20 * 20
        m = R[:, a:a+n].reshape(len(js), -1, 20).mean(2); mm = m.mean(0); dev = m - mm
        dv = (V[:, a+n-1] - V[:, a]).mean() / (n / 1000.0)
        print('  %4d-%4d ms: mean reading %9.0f..%9.0f nA | repeat spread rms %6.0f worst %6.0f nA | OUT+ slope %8.4f V/s = %8.0f nA in 47 uF | not LOW %3.0f %%, bad %3.0f %%' % (
            lo, hi, mm.min(), mm.max(), np.sqrt((dev**2).mean()), np.abs(dev).max(), dv, dv * 47e-6 * 1e9, 100 * (G[:, a:b] != 0).mean(), 100 * (Bd[:, a:b] != 0).mean()), flush=True)
    m = R[:, 2300:2840].reshape(len(js), -1, 20).mean(2)
    print('  at rest 2.25-2.8 s: 20 ms means sd %.0f nA (noise floor of this check)' % (m - m.mean(1, keepdims=True)).std(), flush=True)
