# Is it the KP184 or the auto-range? Range changed ONCE by hand with the KP184 at 45 mA, and KP184 switch-on with the range fixed. 12-16
import re, sys, time
H = "G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/docs/bringup/HW26-data/"
sys.argv = [H + "kpforced.py", "1", "1000", "5"]
src = open(H + "rangeload.py", encoding="utf-8").read().split("\ntry:")[0].replace("__file__", repr(H + "rangeload.py")); exec(src)
def grab(c, n=2048, d=0.0):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter()
    while time.perf_counter() - t < d / 1000: pass
    s.write(f"log {n}\r".encode()); t = time.perf_counter(); b = b""; last = t
    while time.perf_counter() - t < 8:
        d = s.read(65536); b += d
        if d: last = time.perf_counter()
        elif time.perf_counter() - last > .4: break
    w = b.decode("utf-8", "replace")
    return w, [(float(a), int(c), float(m) * (1e-3 if u == "uA" else 1)) for a, c, m, u in re.findall(r"\d+\s+([\d.]+) us\s+IN([012])\s+\d+\s+[\d.]+ V\s+(-?[\d.]+) (mA|uA)", w)]
def stat(): return " ".join(cmd("acq stats", .6, None).split())
try:
    kp("load_on", "false"); kp("mode", "CC")
    for c in ("clear", "vout 0", "range auto", "iset ma 1000"): cmd(c)
    cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); print(" ".join(cmd("k1 1", .6, None).split())[:200]); cmd("vout 5", .8, None)
    cmd("range mid", .4, None); kp("cc_set", "0.045"); kp("load_on", "true"); time.sleep(.6); print("45 mA set:", lab("get", "kunkin_kp184", "load_on"), lab("get", "kunkin_kp184", "i_meas"), stat()[-330:], flush=True)
    got = 0
    for k in range(60):
        frm, to = (("mid", "high"), ("high", "mid"))[k % 2]; d = (k // 2 % 15) * .7
        cmd("range " + frm, .3, None); time.sleep(.1); w, p = grab("range " + to, 2048, d)
        ch = [i for i in range(1, len(p)) if p[i][1] != p[i-1][1]]
        if k < 30 and not ch: print(to, f"{d:.1f} ms: only", {"012"[c]: sum(x[1] == c for x in p) for c in (0, 1, 2)}, flush=True)
        if not ch or ch[0] < 20 or ch[0] > 960: continue
        open(f"D:/pio-build/tmp/forced{k}.txt", "w", encoding="utf-8").write(w); i = ch[0]; t0 = p[i][0]; got += 1
        before = [x[2] for x in p[max(0, i-200):i]]
        bins = [(0, 10), (10, 20), (20, 50), (50, 100), (100, 250), (250, 500), (500, 1000), (1000, 2600)]
        print(f"{frm} -> {to} {d:.1f} ms, before {sum(before)/len(before):.1f} mA | after, us: " + ", ".join(f"{a}-{b}: {sum(y)/len(y):.1f}" for a, b in bins for y in [[x[2] for x in p[i:] if a <= x[0]-t0 < b]] if y), flush=True)
        if got >= 8: break
    kp("load_on", "false"); time.sleep(.3)
    for fixed in ("high", "mid"):
        kp("cc_set", "0.03"); cmd("range " + fixed, .4, None)
        for k in range(1):
            stat(); time.sleep(.2); kp("load_on", "true"); time.sleep(.3); time.sleep(.7); r = stat(); kp("load_on", "false"); time.sleep(.3)
            m = re.search(r"IN[12] INA_IN_\w+ n \d+ .*?I mean (.*?rms [\d.]+ \w+)", r); print(f"switch-on 30 mA, range fixed {fixed}:", m.group(1) if m else r[:300], flush=True)
finally:
    print("load off:", kp("load_on", "false"), flush=True)
    for c, w in (("range auto", .3), ("vout 0", .6), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .3)): print(f"[{c}]", " ".join(cmd(c, w, None).split())[:160], flush=True)
