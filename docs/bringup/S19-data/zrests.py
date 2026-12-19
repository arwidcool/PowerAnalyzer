# zrests.py T0 T1: every stretch where OUT+ stood still over 1.5 s: voltage, length, mean reading at 1-3 s and after 3 s
import sys
t0, t1 = float(sys.argv[1]), float(sys.argv[2]); R = []
for l in open("D:/pio-build/tmp/spool/readings.log"):
    p = l.split()
    if len(p) == 3 and p[1] != "E" and t0 <= float(p[0]) <= t1: R.append((float(p[0]), float(p[1]), float(p[2])))
i = 1; prev = None
while i < len(R):
    j = i
    while j + 1 < len(R) and abs(R[j + 1][1] - R[i][1]) < 0.003: j += 1
    if R[j][0] - R[i][0] > 1.5 and R[i][1] > 0.3:
        a = [x[2] for x in R[i:j + 1] if 1 <= x[0] - R[i][0] < 3]; b = [x[2] for x in R[i:j + 1] if x[0] - R[i][0] >= 3]
        m = lambda v: f"{sum(v)/len(v):+6.0f}" if v else "     ."
        print(f"{R[i][0]-t0:6.1f} s  {R[i][1]:7.3f} V (from {prev if prev is not None else 0:6.2f})  {R[j][0]-R[i][0]:5.1f} s  1-3 s {m(a)}  >3 s {m(b)} nA", flush=True)
    if R[j][0] - R[i][0] > 0.4: prev = R[i][1]
    i = j + 1
