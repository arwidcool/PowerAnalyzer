# zstepplot.py zsoak-N.log out.png "title": voltage steps on top, shown current below (0.1 s readings and 1 s means)
import sys, matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
r = [tuple(map(float, l.split())) for l in open(sys.argv[1]) if len(l.split()) == 3]
t = [x[0] for x in r]; v = [x[1] for x in r]; i = [x[2] for x in r]
fig, (a, b, c) = plt.subplots(3, 1, figsize=(15, 9), sharex=True, gridspec_kw={"height_ratios": [1, 2, 2]})
a.plot(t, v, color="#333", lw=1.4); a.set_ylabel("OUT+ V"); a.grid(alpha=.25)
m = []
for s in range(int(t[0]), int(t[-1]) + 1):
    x = [y for u, y in zip(t, i) if s <= u < s + 1]
    if x: m.append((s + .5, sum(x) / len(x)))
for ax, lim in ((b, 260), (c, 60)):
    ax.axhspan(-5, 5, color="#bfe6bf", zorder=0); ax.axhline(0, color="#888", lw=.6)
    ax.plot(t, i, color="#c0392b", lw=.6, alpha=.45, label="0.1 s readings")
    ax.plot([p[0] for p in m], [p[1] for p in m], color="#c0392b", lw=2.0, label="1 s mean")
    ax.set_ylim(-lim, lim); ax.set_ylabel("shown nA"); ax.grid(alpha=.25)
b.legend(loc="lower right", fontsize=9); c.set_xlabel("s"); c.set_title("same, zoomed to +-60 nA", fontsize=10)
on = [x for x in m if x[0] > 60]; n5 = sum(1 for x in on if abs(x[1]) <= 5); n20 = sum(1 for x in on if abs(x[1]) <= 20)
fig.suptitle(sys.argv[3] + "\nGreen band: the 5 nA goal. From 60 s on: %d of %d seconds within 5 nA, %d within 20 nA" % (n5, len(on), n20, ), fontsize=11)
fig.tight_layout(); fig.savefig(sys.argv[2], dpi=110); print("seconds", len(m), "from 60 s within 5 nA", n5, "of", len(on), "within 20", n20)
