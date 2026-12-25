"""Every fixed item again, on the build that is on the unit. python -u recheck.py [name ...]; none = all, about 6 min in parts:
a = vals fps60 pl rate1 onoff rdr | b = cct6 | c = rg2 iv3 | d = acc2 hold2 | e = qload close6 | f = page. Prints PASS or FAIL per test as it ends, exit 1 on any FAIL.
Needs the KP184 on the output, the zero sweep over (65 s after a start), no other stream reader. Raw data goes to D:/pio-build/raw."""
import subprocess, sys, os, re, time
H = os.path.dirname(os.path.abspath(__file__)); O = "D:/pio-build/tmp/recheck-" + time.strftime("%m%d-%H%M%S"); os.makedirs(O)
def num(p, t, d=float("nan")):
    m = re.search(p, t); return float(m[1]) if m else d
def pl(t):   return [("frames missing", num(r"missing (\d+)", t), 0), ("longest pause, us", num(r"max (\d+)", t), 12), ("pauses of 7 us or more, %", num(r"more ([\d.]+) %", t), 5)]
def rate(t): return [("current readings a second under 800,000", 800000 - min([int(x) for x in re.findall(r"I\s+(\d+)/s", t)] or [0]), 400), ("voltage readings a second under 200,000", 200000 - min([int(x) for x in re.findall(r"V\s+(\d+)/s", t)] or [0]), 100)]
def onoff(t):
    off = [float(x) for x in re.findall(r"'off ([\d.]+)'", t)]; g = [(float(a), float(b)) for a, b in re.findall(r"([\d.]+) s: ([\d.]+) ms", t)]
    return [("frames missing", num(r"missing (\d+)", t), 0), ("gap after output off, ms", max([b for a, b in g if any(-.1 < a - o < 1.2 for o in off)] or [0.]) if off else float("nan"), 4.5), ("gap after output on, ms", max([b for a, b in g] or [0.]) if off else float("nan"), 1)]
def rdr(t):  return [("frames missing", num(r"missing (\d+)", t), 0)]
def cc(t):
    s = [float(x) for x in re.findall(r"swing\s+([\d.]+) mA", t)]; return [("CC points over", num(r"points, (\d+) over", t), 0), ("CC points not measured of 24", 24 - len(s), 0), ("worst swing, mA", max(s or [float("nan")]), 1)]
def rg(t):
    b = 0; n = 0; ch = 0
    for m in re.finditer(r"^(\S+)\s+set\s+([\d.]+) mA: raw\s+([\d.]+) mA.*?% \[(\d+), (\d+), (\d+)\] changes (\d+) in ([\d.]+)", t, re.M):
        real = float(m[3]); m = [m[0], m[1], m[2]] + [m[k] for k in range(4, 9)]   # 80 to 100 % of MID's limit by the raw samples fits both: MID or HIGH, few changes
        want = 0 if m[1] == "off" else 2 if m[1].startswith("fhigh") or m[1] == "scpi3" else 1 if m[1].startswith("fmid") or m[1] in ("scpi0.04", "auto30") or float(m[2]) < 35 else 2
        n += 1; b += (int(m[4]) + int(m[5]) if m[1].startswith('a') and 32 <= real <= 40 else int(m[3 + want])) < 90; ch = max(ch, int(m[6]) if float(m[7]) > 3 else 0)
    return [("loads in the wrong range", b, 0), ("range tests not run of 19", 19 - n, 0), ("range changes in 4 s", ch, 2)]
def iv(t):   return [("HIGH with no load, mA", max([abs(float(x)) for x in re.findall(r"^\s+0 mA.*?mean\s+(-?[\d.]+)", t, re.M)] or [float("nan")]), 1)]
def acc(t):
    v = [float(x) for x in re.findall(r"MEAS ([-+][\d.]+) mV", t)]; return [("set voltages not measured of 14", 14 - len(v), 0), ("set voltages outside 0 to +0.5 mV", sum(not 0 <= x <= .5 for x in v), 0), ("worst, mV outside", max([max(-x, x - .5, 0) for x in v] or [float("nan")]), 0)]
def load(t): return [("worst loop pass with page-like questions, ms", num(r"worst (\d+)", t) / 1000, 4), ("frames missing", num(r"missing (\d+)", t), 0)]
def close(t): return [("CC starts close over the load that swing, of 12", num(r"^(\d+) swing", t.splitlines()[-1] if t else ""), 0)]
def page(t):
    r = re.findall(r"^(PASS|FAIL) ([^:\n]*)", t, re.M); return [("page: " + w[:36], float(p == "FAIL"), 0) for p, w in r] or [("page check did not run", 1, 0)]
def hold(t): p = [int(x) for x in re.findall(r"pass (\d+)", t)]; return [("loop passes over 7 ms", len(p) if "same" in t else float("nan"), 0)]
def vals(t): return [("wrong samples during DAC writes", num(r"wrong (\d+)", t), 0), ("samples not measured during DAC writes", num(r"not measured (\d+)", t), 0)]
def fps(t):
    v = [float(x) for x in re.findall(r"^graph.*?: ([\d.]+) a second", t, re.M)]; return [("graph page under 60 frames a second by", 60 - min(v) if len(v) == 4 else float("nan"), 0)]
A = {"vals": (["vals.py"], 190, vals), "fps60": (["fps60.py"], 60, fps), "pl": (["pl.py"], 45, pl), "rate1": (["rate1.py", "rc"], 45, rate), "onoff": (["onoff.py"], 45, onoff), "rdr": (["rdr.py", "20", "0"], 30, rdr),
     "cct6": (["cct6.py", "1.5,4,8,12", "10,30,100,300,1000,2000", "", "RC"], 150, cc), "rg2": (["rg2.py"], 230, rg), "iv3": (["iv3.py"], 80, iv), "acc2": (["acc2.py"], 70, acc), "hold2": (["hold2.py", "36", "1"], 60, hold),
     "qload": (["qload.py", "60"], 90, load), "close6": (["close6.py"], 110, close), "page": (["node", "D:/pio-build/PowerAnalyzer-app/lead/pagecheck.mjs"], 170, page)}
def safe():
    subprocess.run([sys.executable, "-c", "from cclib import *\nw('OUTP OFF'); kp('load_on','false'); con('range auto'); w('VOLT 5'); w('CURR 0.1')"], cwd=H, timeout=25, creationflags=0x08000000)
bad = 0
for n in sys.argv[1:] or A:
    a, lim, f = A[n]; p = O + "/" + n + ".txt"
    with open(p, "w") as o:
        try: subprocess.run(a if a[0] == "node" else [sys.executable, "-u"] + a, cwd=H, stdout=o, stderr=subprocess.STDOUT, timeout=lim, creationflags=0x08000000)
        except subprocess.TimeoutExpired: o.write("\ntime limit\n"); o.flush(); safe()
    t = open(p, errors="replace").read(); r = f(t)
    if not re.search(r'0,"No fault"', t) and n != "rdr": r.append(("no fault read", 1, 0))
    for w, x, l in r:
        ok = x <= l; bad += not ok; print("%s  %-6s %-42s %10.3f  limit %g" % ("PASS" if ok else "FAIL", n, w, x, l), flush=True)
safe(); print("%d FAIL, files in %s" % (bad, O)); sys.exit(bad > 0)
