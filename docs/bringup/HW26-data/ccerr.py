# Error of the board's current as the firmware computes it (Cal::current: saved line, zero table, HIGH load term) for ccal.py files.
import csv, sys
def board(g, x, z, vo):
    if g == "mid": return x * (1 - 7071e-6) + 15439 - z
    c = (x * (1 - 7311e-6) + 2120000 - z) / 1e3; return (c + .54 * (max(vo, 4.5) * 1000 - 5400) * min(max(c, 0), 250000) / 250000) * 1e3
for f in sys.argv[1:]:
    for r in csv.reader(open(f)):
        t, x, z, vo = map(float, r[2:6]); e = board(r[1], x, z, vo) - t
        print(f"{f:14} OUT {vo:7.3f} {r[1]:4} true {t/1e6:10.4f} mA  error {e/1e6:+.4f} mA ({e/t*100:+.2f} %)  limit error {t/1e6-float(r[0]):+.3f} mA", flush=True)
