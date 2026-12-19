# zlive.py T0 [T1]: page spool between two epochs. Splits readings into moving (OUT+ changed over 2 mV in the last
# 0.25 s), just settled (up to 1 s after the last move) and at rest; per group the share over 40 and 200 nA, and how long
# after a move the value stays frozen (same value as the reading before).
import sys
t0 = float(sys.argv[1]); t1 = float(sys.argv[2]) if len(sys.argv) > 2 else 9e18
R = []
for l in open("D:/pio-build/tmp/spool/readings.log"):
    p = l.split()
    if len(p) == 3 and p[1] != "E":
        t = float(p[0])
        if t0 <= t <= t1: R.append((t, float(p[1]), float(p[2])))
g = {"moving": [], "0-1 s after": [], "1-3 s after": [], "rest >3 s": []}
last = -1e9; frozen = []; fr0 = None
for i in range(3, len(R)):
    t, v, na = R[i]
    if v < 0.3: last = t; continue
    if max(abs(v - R[j][1]) for j in (i - 1, i - 2)) > 0.002: last = t; fr0 = t
    d = t - last
    k = "moving" if d == 0 else "0-1 s after" if d < 1 else "1-3 s after" if d < 3 else "rest >3 s"
    g[k].append(na)
    if fr0 is not None and d > 0 and na != R[i - 1][2]: frozen.append(t - fr0); fr0 = None
for k, a in g.items():
    if not a: continue
    b = sorted(abs(x) for x in a); n = len(b)
    print(f"{k:12s} n {n:5d}  median {b[n//2]:5.0f}  90 % {b[int(n*0.9)]:5.0f}  worst {b[-1]:6.0f} nA  over 40 nA {100*sum(x>40 for x in b)/n:4.1f} %  over 200 nA {100*sum(x>200 for x in b)/n:4.1f} %  exactly 0: {100*sum(x==0 for x in b)/n:4.1f} %", flush=True)
if frozen:
    f = sorted(frozen); print(f"frozen after the last move: median {f[len(f)//2]:.2f} s, 90 % {f[int(len(f)*0.9)]:.2f} s, longest {f[-1]:.2f} s, n {len(f)}")
