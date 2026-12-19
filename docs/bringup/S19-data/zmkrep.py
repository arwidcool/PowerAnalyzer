# zmkrep.py: step file of identical repeated steps, to measure how well the raw reading repeats after the same step
# (the limit of any software correction). Hold off, relay closed, nothing on the posts.
L = ["0.0 scpi CURR 0.1", "0.1 scpi VOLT 5.000", "0.2 scpi OUTP ON"]; t = 10.0
for hi, lo, n in ((9.0, 5.0, 10), (13.0, 1.0, 7)):
    for i in range(n):
        L.append("%.3f scpi VOLT %.3f" % (t, hi)); t += 3.0
        L.append("%.3f scpi VOLT %.3f" % (t, lo)); t += 3.0
L.append("%.3f scpi VOLT 5.000" % t)
open("raw-casesR.txt", "w").write("\n".join(L) + "\n"); print("raw-casesR.txt", len(L), "lines", t + 3, "s")
