# zarcfit.py SCAN.txt k:v0:v1 ...: sag and skew (nA) of each zero-table segment from a zscan50 record, least squares on what
# the line between the segment's end readings leaves. Prints the 'cal za' lines and what would be left.
import sys
R = {}
for l in open(sys.argv[1]):
    p = l.split()
    if len(p) == 4 and p[1] == "V": R[round(float(p[0]), 3)] = float(p[2])
for a in sys.argv[2:]:
    k, v0, v1 = a.split(":"); v0 = float(v0); v1 = float(v1)
    pts = sorted(v for v in R if v0 - 1e-6 <= v <= v1 + 1e-6)
    e0, e1 = R[pts[0]], R[pts[-1]]
    X = []
    for v in pts[1:-1]:
        t = (v - v0) / (v1 - v0); P = 4 * t * (1 - t); Q = P * (1 - 2 * t)
        X.append((P, Q, R[v] - (e0 + (e1 - e0) * t), v))
    spp = sum(x[0] * x[0] for x in X); sqq = sum(x[1] * x[1] for x in X); spq = sum(x[0] * x[1] for x in X)
    spy = sum(x[0] * x[2] for x in X); sqy = sum(x[1] * x[2] for x in X)
    det = spp * sqq - spq * spq
    sag, skew = ((spy * sqq - sqy * spq) / det, (sqy * spp - spy * spq) / det) if abs(det) > 1e-9 and len(X) > 2 else (spy / spp, 0.0)
    sag = max(-508, min(508, 4 * round(sag / 4))); skew = max(-508, min(508, 4 * round(skew / 4)))
    left = [x[2] - sag * x[0] - skew * x[1] for x in X]
    print(f"cal za {k} {sag:.0f} {skew:.0f}   # {v0}-{v1} V, ends {e0:+.0f} {e1:+.0f}, left {min(left):+.0f} to {max(left):+.0f} nA", flush=True)
