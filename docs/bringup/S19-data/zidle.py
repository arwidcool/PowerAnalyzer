# zidle.py out.txt secs: output off, nothing on the posts. Every 2 s: 'cal terms' (LOW reading na, OUT+ uV) and the
# auto-zero value from 'cal show'. Shows how the idle zero moves with the idle OUT+ voltage after a session.
import sys, time, re
sys.path.insert(0, "D:/pio-build/tmp/z"); from nlib import Con
c = Con(); o = open(sys.argv[1], "w"); T0 = time.time()
def P(s): print(s, flush=True); o.write(s + "\n"); o.flush()
P("t_s na_nA out_uV az_low_nA still_ms back_nA")
while time.time() - T0 < float(sys.argv[2]):
    t = time.time() - T0
    a = c("cal terms", .35); b = c("cal show", .6)
    m = re.search(r"na (-?\d+).*?still (\d+) ms.*?out (-?\d+) uV", a); k = re.search(r"back (-?\d+)", a); z = re.search(r"auto-zero: low (-?\d+) nA", b)
    if m and z: P(f"{t:6.1f} {m.group(1):>6} {m.group(3):>7} {z.group(1):>5} {m.group(2)} {k.group(1) if k else '?'}")
    else: P(f"{t:6.1f} ? {a[:60]!r} {b[:40]!r}")
    time.sleep(max(0, 2 - (time.time() - T0 - t)))
