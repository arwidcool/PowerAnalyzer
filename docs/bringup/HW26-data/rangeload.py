# Switching times and steadiness of the software range with the KP184 as a real load, 5 V, K1 closed. KP184 in CC,
# reads low under 50 mA: the board's own current tells the range. Uses rangetime.py's parts. 12-16
import re, subprocess, sys, time
src = open(__file__.replace("rangeload", "rangetime"), encoding="utf-8").read().split("try:")[0]; exec(src)
LAB = "C:/Users/CIA/Documents/Lab Interface"
def lab(*a):
    r = subprocess.run([LAB + "/.venv/Scripts/python.exe", "tools/labctl.py", *a], cwd=LAB, capture_output=True, text=True, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)
    return (r.stdout + r.stderr).strip()[:120]
def kp(i, v): return lab("set", "kunkin_kp184", i, v, "--confirmed")
def step(arm, on):
    cmd(arm); s.reset_input_buffer(); kp("load_on", "true" if on else "false"); r = wait(1.0)
    if "PowerAnalyzer SMU" in r: raise SystemExit("RESET")
    m = re.search(r"range time: (\S+), IN(\d), limit (\d+), frame \+(\d+) counts, first (-?\d+), DAC (-?\d+), pause (\d+)", r)
    if not m: return None
    first = int(m.group(5)); real = over(r, int(m.group(3))) if arm.endswith("high") else None
    return (m.group(1), int(m.group(2)), -(real if real is not None else first) * 1.25 + int(m.group(4)) / 200, r, first - int(m.group(6)))
def over(r, limit):
    """Frame of the first MID sample where the load itself (reading + 48 us x slope: 47 uF recharging after LOW) is over the limit."""
    p = [(int(f), int(c)) for f, c, ch in re.findall(r"(-?\d+):(\d+)/(\d)", r) if ch == "1" and c != "0"]
    e = [(fb, b + 19 * (b - a) > limit) for (fa, a), (fb, b) in zip(p, p[1:]) if fb - fa == 2 and fb <= 1]
    k = len(e)
    while k > 0 and e[k - 1][1]: k -= 1   # the crossing that led to the switch: over from there to the end
    early = [f for f, hi in e[:k] if hi]
    if early: print("  over and back under before the switch, at frames", early, flush=True)   # seen: the first two samples, amplifier settling
    if k < len(e): return e[k][0]
    return 0 if p else None
def ext(): return " ".join(cmd("range extend", .5, None).split())[:150]
def moves(): m = re.search(r"(\d+) up, (\d+) down", ext()); return (int(m.group(1)), int(m.group(2))) if m else None
try:
    print("load off:", kp("load_on", "false"), "| CC:", kp("mode", "CC"), lab("get", "kunkin_kp184", "mode"), flush=True)
    for c in ("clear", "vout 0", "range auto", "iset ma 1000"): cmd(c)
    cmd("range limit mid 40", .5, None); cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None)
    cmd("k1 1", .6, None); VO = sys.argv[3] if len(sys.argv) > 3 else "5"; cmd("vout " + VO, .8, None); print("VOUT", VO, flush=True)
    print("no load:", ext(), "| keithley", lab("get", "keithley_2000", "fetch"), flush=True)
    BIG = int(sys.argv[2]) if len(sys.argv) > 2 else 200   # mA of the big step
    if BIG > 600: cmd("iset ma 2000")
    for ma, jobs in ((30, (("range time", 1, "load on"), ("range time down", 0, "load off"))),
                     (BIG, (("range time high", 1, "load on, up to HIGH"), ("range time down", 0, "load off")))):
        print(f"KP {ma} mA:", kp("cc_set", str(ma / 1000)), flush=True); got = [[] for _ in jobs]
        for k in range(N):
            for j, (arm, on, _) in enumerate(jobs): got[j].append(step(arm, on))
            if k == 0:
                for g in got: print(g[0][3][g[0][3].index("range time:"):][:420] if g[0] else "no mark", flush=True)
        for j, (_, _, name) in enumerate(jobs): show(f"KP {ma} mA, {name}", got[j])
        print(ext(), flush=True)
    print("steady load, range changes in 2 s:", flush=True)
    for ma in ((0, 20, 60, 100, 500, 1000) if BIG > 600 else (0, 20, 35, 45, 50, 60, 100, 200)):
        if ma: kp("cc_set", str(ma / 1000)); kp("load_on", "true")
        time.sleep(.5); a = moves(); time.sleep(2); e = ext(); b = moves()
        st = " ".join(cmd("acq stats", .6, None).split())[10:170]
        print(f"  {ma:4} mA: {a} -> {b} | {e[13:60]} | V {lab('get', 'keithley_2000', 'fetch')} | {st}", flush=True)
finally:
    print("load off:", kp("load_on", "false"), lab("get", "kunkin_kp184", "load_on"), flush=True)
    for c, w in (("acq", .4), ("range extend", .3), ("vout 0", .6), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .3)): print(f"[{c}]", " ".join(cmd(c, w, None).split())[:330], flush=True)
