# MID and HIGH lines and the current limit from the sweeps, loaded into the board, not saved ('save' as argument saves).
import csv, sys
rd = lambda f: [(r[1], float(r[0]), *map(float, r[2:6])) for r in csv.reader(open(H + f))]   # range, asked, true nA, raw nA, zero nA, OUT
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[1:]; H = __file__.replace("\\", "/").rsplit("/", 1)[0] + "/"; sys.argv = ["x", "none"]
def mmx(P):   # line y = k x + o with the smallest worst error
    best = None
    for i in range(len(P)):
        for j in range(len(P)):
            if P[j][0] - P[i][0] < 1e6: continue
            k = (P[j][1] - P[i][1]) / (P[j][0] - P[i][0]); d = [y - k * x for x, y in P]; o = (max(d) + min(d)) / 2; e = (max(d) - min(d)) / 2
            if best is None or e < best[0]: best = (e, k, o)
    return best
C = rd("cc-6.csv")
mid = [(x, t + z) for g, a, t, x, z, v in C if g == "mid"] + [(x, t + z) for g, a, t, x, z, v in rd("cc-4.csv") + rd("cc-7.csv") if g == "mid"]
hi = [(x, t + z) for g, a, t, x, z, v in C + rd("cc-7.csv") if g == "high" and t > 45e6]
em, km, om = mmx(mid); eh, kh, oh = mmx(hi)
F = [("mig", round((km - 1) * 1e6)), ("mio", round(om)), ("hig", round((kh - 1) * 1e6)), ("hio", round(oh / 1000))]
lim = {1: 4.0150, 10: 12.3241, 100: 102.779, 1000: 999.522}   # 3 A (i5): the 2.8 A reading of cc-7 carried on along the line
F += [(f"i{n+1}", round(lim[m] * 1000)) for n, m in enumerate((1, 10, 100, 1000))] + [("i5", 2994447)]
print("MID worst left", round(em / 1e3, 1), "uA   HIGH worst left", round(eh / 1e6, 3), "mA"); print(F, flush=True)
if "dry" not in A:
    exec(src.split("ok = False")[0])
    if lab("get", "korad_ka3005ps", "output") != "true": raise SystemExit("KORAD off")
    for n, v in F: cmd(f"cal set {n} {v}", .4, None)
    print(cmd("cal show", .6, None), flush=True)
    if "save" in A: print(cmd("cal save", 2, None), flush=True)
