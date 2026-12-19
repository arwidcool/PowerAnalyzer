# zmkcases.py: step files for the 1 ms raw records of the capacitor model work (hold off, relay closed, nothing on the posts).
# raw-casesA.txt = build set, raw-casesB.txt = check set (never fitted on). No rest between 3.1 and 3.7 V (INA bias jump).
import random
def write(name, plan):
    t = 0.3; L = ["0.0 scpi CURR 0.1", "0.1 scpi VOLT %.3f" % plan[0][0], "0.2 scpi OUTP ON"]
    for v, d in plan:
        L.append("%.3f scpi VOLT %.3f" % (t, v)); t += d
    open(name, "w").write("\n".join(L) + "\n"); print(name, len(plan), "steps", round(t, 1), "s")
def dip(hi, lo, d, back): return [(hi, 6.0), (lo, d), (back, 5.0)]
A = [(5.0, 10.0), (13.0, 3.0), (5.0, 4.0), (9.15, 6.0), (6.5, 5.0)]
for lo, d in ((0.3, 0.3), (0.3, 1.0), (0.3, 3.0), (1.0, 1.0), (2.0, 1.0), (4.0, 1.0)): A += dip(9.15, lo, d, 6.5)
A += [(1.0, 4.0), (15.0, 4.0), (1.0, 4.0), (0.5, 3.0), (8.0, 3.0), (0.5, 3.0), (5.0, 4.0)]
r = random.Random(11); v = 5.0
for i in range(140):
    v = min(15.2, max(0.3, v + r.choice((-1, 1)) * r.uniform(0.1, 1.3)))
    if 3.1 < v < 3.7: v = 3.9
    A.append((round(v, 3), 2.0 if i % 20 == 19 else 0.11))
A.append((5.0, 5.0))
r = random.Random(23); B = [(4.0, 10.0)]
for i in range(26):
    hi = r.uniform(6, 15.2); lo = r.uniform(0.3, 2.9); back = r.uniform(4, 14)
    B += [(round(hi, 2), r.uniform(1.5, 5)), (round(lo, 2), r.choice((0.2, 0.5, 1.0, 2.0))), (round(back, 2), r.uniform(2, 4))]
B.append((5.0, 5.0))
write("raw-casesA.txt", A); write("raw-casesB.txt", B)
