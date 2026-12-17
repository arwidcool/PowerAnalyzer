# 1 A limit against the KP184 in CV: does the limit hold steady? Snap-on against ramped, small and large drop. Samples with 'log 2048'.
import re, sys
s = open("snapon.py", encoding="utf-8").read().split("good = n = 0")[0].replace('__file__.replace("\\\\", "/").rsplit("/", 1)[0]', '"."'); exec(s)
def trace():
    s_ = globals()["ser"] if "ser" in globals() else globals()["s"]; s_.reset_input_buffer(); s_.write(b"log 2048\r"); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < 8 and b"log end" not in b: b += s_.read(8192)
    r = re.findall(r"(\d+) +(\d+\.\d+) us +IN(\d) +(\d+) +(\d+\.\d+) V +(\S+)", b.decode("utf-8", "replace"))
    i = [(float(x[4]) * 1e6 - 50080) / 400 for x in r if x[2] == "2" and x[5] not in ("drop", "blank")]; v = [float(x[4]) * 6.49 for x in r if x[2] == "3"]
    return (f"I {min(i):.0f} to {max(i):.0f} mA, OUT+ {min(v):.2f} to {max(v):.2f} V" if i and v else "no samples " + b[-120:].decode("utf-8", "replace"))
try:
    del s
except NameError: pass
exec(src.split("ok = False")[0]); KP = lambda i, v: lab("set", "kunkin_kp184", i, str(v), "--confirmed")
try:
    KP("load_on", "false"); KP("mode", "CV"); lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "autorange_dci", "false"); lab("set", "keithley_2000", "range_dci", "3")
    for c in ("vout 0", "k1 0", "sense 0", "range auto"): cmd(c)
    up()
    for vs, kv, ma, ramp in ((6.5, 5, 1000, 0), (10, 8, 1000, 0), (10, 6.5, 1000, 0), (10, 5, 1000, 1), (10, 5, 700, 0), (10, 5, 1000, 0)):
        cmd(f"iset ma {100 if ramp else ma}"); cmd(f"vout {vs}"); time.sleep(1.2); KP("cv_set", kv); KP("load_on", "true"); time.sleep(.6)
        if ramp:
            for m in range(200, ma + 1, 100): cmd(f"iset ma {m}", .15, None)
        time.sleep(.5); a = amps(); tr = trace(); f = one(cmd("faults", .4, None)); bad = "supply_drop" in f.split("counts")[0] or "ilim" in f.split("counts")[0]
        print(f"set {vs} V, KP {kv} V, {ma} mA, {'ramped ' if ramp else 'snap-on'}: Keithley {a:8.2f} mA | {tr} |", f.split("counts")[0][:60], flush=True)
        KP("load_on", "false"); cmd("vout 0", .4)
        if bad: up()
finally:
    KP("load_on", "false")
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    KP("mode", "CC"); KP("cc_set", .1)
