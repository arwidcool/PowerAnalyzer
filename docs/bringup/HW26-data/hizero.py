# MID and HIGH zero with no load against the table saved in the board. Writes nothing.
#   hizero.py OUT.csv V V V ...
import re, sys
H = __file__.replace("\\", "/").rsplit("/", 1)[0]; src = open(H + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
c = open(H + "/ccal.py", encoding="utf-8").read(); exec(c[c.index("def raw(g):"):c.index("def outv")])
LN = {"mid": (-7071, 15439), "high": (-7311, 2120000)}
try:
    lab("set", "kunkin_kp184", "load_on", "false", "--confirmed")
    for k in ("vout 0", "k1 0", "sense 0", "range high", "clear", "iset ma 100"): cmd(k)
    zeros(); cmd("en lmr 1", .7, None); cmd("en cos 1", 1, None); cmd("acq start", .5, None); cmd("k1 1", .5, None)
    for n, v in enumerate(map(float, A[2:])):
        cmd(f"vout {v}"); time.sleep(2 + v * .05); o = f"{v:5.2f} V"; row = [v]
        for g in ("mid", "high"):
            cmd("range " + g); time.sleep(.8); q = [raw(g) for _ in range(4 if g == "mid" else 10)]; x = sum(q) / len(q); k, b = LN[g]; y = x * (1 + k * 1e-6) + b; z = zero(g, v); row += [x, z]
            o += f"   {g}: raw {x/1e6:8.4f}  line {y/1e6:8.4f}  table {z/1e6:8.4f}  reads {(y-z)/1e6:+.4f} mA  spread {(max(q)-min(q))/1e6:.3f}"
        print(o, flush=True); open(A[1], "a" if n else "w").write(",".join(f"{w:.2f}" for w in row) + "\n")
finally:
    for k, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(k, w, None)
