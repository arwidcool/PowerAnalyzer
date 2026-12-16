# One guard trip on purpose, as run 27.27: vout V, limit mA, KP184 CV switched on. Then the 18 ms before the trip ('log trip').
#   trace.py OUT.csv VOUT MA KPV
import re, sys
src = open(__file__.replace("\\", "/").rsplit("/", 1)[0] + "/calvolt.py", encoding="utf-8").read(); A = sys.argv[:]; sys.argv = ["x", "none"]
exec(src.split("ok = False")[0])
KP = lambda i, v: lab("set", "kunkin_kp184", i, str(v), "--confirmed")
try:
    KP("load_on", "false"); KP("mode", "CV"); KP("cv_set", A[4]); lab("set", "keithley_2000", "function", "DCI"); lab("set", "keithley_2000", "autorange_dci", "false"); lab("set", "keithley_2000", "range_dci", "3")
    if lab("get", "korad_ka3005ps", "output") != "true": lab("set", "korad_ka3005ps", "output", "true", "--confirmed"); time.sleep(5)
    for c in ("vout 0", "k1 0", "sense 0", "range high", "clear", "iset ma 100"): cmd(c)
    print(one(cmd("en lmr 1", .7, None))[:120], "|", one(cmd("en cos 1", 1, None))[:200], flush=True); cmd("acq start", .5, None); print(one(cmd("k1 1", .5, None))[:120], flush=True); cmd(f"iset ma {A[3]}"); cmd(f"vout {A[2]}"); time.sleep(1.2); print(one(cmd("adc 3", .3))[:120], flush=True)
    s.reset_input_buffer(); KP("load_on", "true"); time.sleep(1.5); print(one(s.read(8000).decode("utf-8", "replace"))[:200], "| Keithley", lab("get", "keithley_2000", "fetch"), flush=True); KP("load_on", "false")
    s.write(b"log trip\r"); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < 12 and b"log end" not in b and b"no trip" not in b: b += s.read(8192)
    r = re.findall(r"(\d+) +(\d+\.\d+) us +IN(\d) +(\d+) +(\d+\.\d+) V +(\S+)", b.decode("utf-8", "replace")); print(len(r), "samples", "" if r else one(b.decode("utf-8", "replace"))[:200], flush=True)
    open(A[1], "w").write("".join(",".join(x) + "\n" for x in r))
    I = [(float(x[1]), (float(x[4]) * 1e6 - 50080) / 400) for x in r if x[2] == "2" and x[5] not in ("drop", "blank")]; V = [(float(x[1]), float(x[4])) for x in r if x[2] == "3"]
    on = next((t for t, i in I if i > float(A[3]) + 60), None)
    if on is None: raise SystemExit("no current step in the trace")
    for t0 in [on - 200 + 50 * k for k in range(60)]:
        a = [i for t, i in I if t0 <= t < t0 + 50]; v = [q for t, q in V if t0 <= t < t0 + 50]
        if a and v: print(f"{t0-on:7.0f} us  I mean {sum(a)/len(a):7.0f} max {max(a):6.0f} mA  IN3 {sum(v)/len(v):.4f} V", flush=True)
finally:
    KP("load_on", "false")
    for c, w in (("vout 0", .5), ("k1 0", .3), ("iset ma 20", .2), ("acq stop", .3), ("range auto", .3), ("en cos 0", .3), ("en lmr 0", .3)): cmd(c, w, None)
    KP("mode", "CC"); KP("cc_set", .1)
