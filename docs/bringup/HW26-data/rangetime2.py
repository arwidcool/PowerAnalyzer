# MID to HIGH and HIGH to MID, K1 open. MID limit 20 mA, past MID's first 2 ms. Up: a slow ramp (low ISET), then ISET
# 1000 mA: the current in the 47 uF jumps to 47 mA. Down: the end of a 1 V/ms ramp. Uses rangetime.py's parts. 12-16
import re, sys, time
src = open(__file__.replace("rangetime2", "rangetime"), encoding="utf-8").read().split("try:")[0]; exec(src)
def seq(setup, steps):
    for c in setup: cmd(c)
    time.sleep(.15); s.reset_input_buffer()
    for c, ms in steps:
        s.write((c + "\r").encode()); t = time.perf_counter()
        while time.perf_counter() - t < ms / 1000: pass
    r = wait(.5); m = re.search(r"range time: (\S+), IN(\d), limit (\d+), frame \+(\d+) counts, first (-?\d+), DAC (-?\d+)", r)
    return (m.group(1), int(m.group(2)), -int(m.group(5)) * 1.25 + int(m.group(4)) / 200, r, int(m.group(5)) - int(m.group(6))) if m else None
try:
    for c in ("clear", "vout 0", "k1 0", "range auto", "iset ma 1000"): cmd(c)
    cmd("range limit mid 20", .5, None); cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); cmd("vout 5", .6, None)
    up = [seq(["iset ma 1000", "vout 5", "iset ma 30"], [("range time high", 4), ("vout 9", 12), ("iset ma 1000", 1)]) for _ in range(N)]
    show("up, jump to 47 mA", up)
    if up[0]: print(up[0][3][-900:], flush=True)
    cmd("iset ma 1000")
    dn = [seq(["vout 5"], [("vout 13", 5), ("range time down", 1)]) for _ in range(N)]
    show("down at the ramp end", dn)
    if dn[0]: print(dn[0][3][-900:], flush=True)
finally:
    for c, w in (("iset ma 1000", .2), ("range limit mid 40", .5), ("range extend", .3), ("vout 0", .6), ("acq stop", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .3)): print(" ".join(cmd(c, w, None).split())[:170], flush=True)
