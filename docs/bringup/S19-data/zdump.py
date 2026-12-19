# zdump.py OUT.txt TAG            : every status line the console gives, tagged, appended to OUT.txt
# zdump.py OUT.txt cmp TAG1 TAG2  : lines that differ between two tags (numbers masked), then both versions
import os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1]
if sys.argv[2] == "cmp":
    a, b = sys.argv[3], sys.argv[4]; d = {a: {}, b: {}}
    for l in open(out, encoding="utf-8"):
        p = l.rstrip("\n").split("|", 2)
        if len(p) == 3 and p[0] in d: d[p[0]].setdefault(p[1], []).append(p[2])
    mask = lambda s: re.sub(r"-?\d+(\.\d+)?", "#", s)
    for c in d[a]:
        x, y = d[a][c], d[b].get(c, [])
        if [mask(s) for s in x] != [mask(s) for s in y]:
            print("== %s differs in text" % c)
            for s in x[:9]: print("  %s: %s" % (a, s.strip()[:230]))
            for s in y[:9]: print("  %s: %s" % (b, s.strip()[:230]))
    sys.exit(0)
tag = sys.argv[2]; sys.argv = [sys.argv[0], out + ".log", "none", "0"]
import zcatch as k
f = open(out, "a", encoding="utf-8"); n = 0
for c in ("ver", "cores", "retain", "boot", "faults", "pins", "pump", "range", "hold", "cmp", "spi", "i2c", "ads", "power", "supply", "rails", "eth", "acq status", "ovp", "fold", "check"):
    for s in k.cout(c, 2.0 if c in ("boot", "check", "pins", "faults") else 1.3): f.write("%s|%s|%s\n" % (tag, c, s)); n += 1
    f.flush()
d = k.state(); f.write("%s|state|%s\n" % (tag, k.fmt(d))); f.close(); print(tag, n, "lines;", k.fmt(d))
