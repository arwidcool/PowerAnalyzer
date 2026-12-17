# zstep CSV: per plateau the mean of the windows 2-4, 5-8, 10-18 ms after arrival, against the saved table.  zan.py CSV RANGE [LATE_MS]
import sys, re, numpy as np
d = np.loadtxt(sys.argv[1], delimiter=","); r = sys.argv[2]; col = {"high": 2, "mid": 3, "low": 4}[r]
tab = [(float(m[1]), float(m[col]) / 1e3) for m in re.finditer(r"^\d+ (\S+) V high (-?\d+) nA  mid (-?\d+) nA  low (-?\d+) nA", open("../HW26-data/zero2-1.txt", encoding="utf-8").read(), re.M)]
g = {"low": 24357e-6}.get(r, 0)
t, v, i = d.T; e = []
for V, z in tab:
    k = np.where(np.abs(v - V) < (.012 if V else .12))[0]
    if len(k) < 6: print(f"{V:5.2f} V  not found"); continue
    k = k[np.cumsum(np.r_[0, np.diff(k) > 40]) == 0]; t0 = t[k[0]]; w = [i[k][(t[k] - t0 >= a) & (t[k] - t0 < b)] for a, b in ((8, 12), (16, 24), (35, 45), (70, 90), (150, 180))]
    m = [x.mean() * (1 + g) if len(x) else np.nan for x in w]; e.append([x - z for x in m]); print(f"{V:5.2f} V  table {z:10.3f}  diff uA at 10 ms {m[0]-z:8.3f}  20 {m[1]-z:8.3f}  40 {m[2]-z:8.3f}  80 {m[3]-z:8.3f}  165 {m[4]-z:8.3f}  n {len(k)}")
e = np.array(e); print("worst ", np.nanmax(np.abs(e[1:]), 0).round(3), " spread (max-min)", (np.nanmax(e[1:], 0) - np.nanmin(e[1:], 0)).round(3))
