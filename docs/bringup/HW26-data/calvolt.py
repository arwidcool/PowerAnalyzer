# S14.1 + 14.2: output voltage, LDO_VOLT, ADS AIN0/AIN1 against the Keithley on the posts, no load. K1 closed, range high, 100 mA limit.
#   python -u calvolt.py wire | cal | check
import _thread, os, re, serial, subprocess, sys, threading, time
# Owner, 12-16: 5 minutes at most per test. At the limit the run stops through its finally block: output off.
def _limit(): print("STOPPED: 5 minute test limit", flush=True); _thread.interrupt_main()
_lim = threading.Timer(float(os.environ.get("BENCH_MAX_S", "300")), _limit); _lim.daemon = True; _lim.start()
L = "C:/Users/CIA/Documents/Lab Interface"; MODE = sys.argv[1] if len(sys.argv) > 1 else "wire"
def lab(*a):
    r = subprocess.run([L + "/.venv/Scripts/python.exe", "tools/labctl.py", *a], cwd=L, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=20, creationflags=subprocess.CREATE_NO_WINDOW)
    return (r.stdout + r.stderr).strip()
s = serial.Serial("COM17", 921600, timeout=.002)
def cmd(c, w=.3, until="\n> "):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w:
        b += s.read(4096)
        if until and until.encode() in b: break
    r = b.decode("utf-8", "replace")
    if not b: raise SystemExit(f"SILENT after [{c}]: power left on, state kept")
    return r
one = lambda r: " ".join(r.split())
def keith():
    v = []
    for k in range(8):
        v.append(float(lab("get", "keithley_2000", "fetch")))
        if len(v) >= 2 and abs(v[-1] - v[-2]) < 2e-5 + 3e-6 * abs(v[-1]): return v[-1]
    return sum(v[-3:]) / 3
def setv(v): cmd(f"vout {v}"); time.sleep(.5 + abs(v) * .02)
ok = False
try:
    print("Keithley", lab("set", "keithley_2000", "function", "DCV"), [f"{k}={lab('get', 'keithley_2000', k)}" for k in ("function", "autorange")], flush=True)
    print("KP load off:", lab("set", "kunkin_kp184", "load_on", "false", "--confirmed"), flush=True)
    if lab("get", "korad_ka3005ps", "output") != "true": print("KORAD on:", lab("set", "korad_ka3005ps", "output", "true", "--confirmed"), flush=True); time.sleep(3)
    for c in ("clear", "vout 0", "k1 0", "sense 0", "range high", "iset ma 100"): cmd(c)
    cmd("en lmr 1", .7, None); print(one(cmd("en cos 1", .9, None))[:130], flush=True)
    cmd("acq start", .5, None); print(one(cmd("k1 1", .5, None))[:130], flush=True); setv(1)
    a = keith(); print(f"1 V: Keithley {a:.6f} V", flush=True)
    if not .9 < a < 1.1: raise SystemExit("wiring: the Keithley does not see the output")
    if MODE == "cal":
        for n in (1, 2):
            cmd(f"cal step vset {n}"); time.sleep(1.2); k = keith(); print(f"vset {n}: Keithley {k:.6f}", one(cmd(f"cal dmm {k:.6f}"))[-60:], flush=True)
        for w in ("ldo", "ads0", "ads1"):
            for n, v in ((1, 1), (2, 14)):
                setv(v); time.sleep(.5); k = keith(); r = one(cmd(f"cal step {w} {n}", 4, "uV")); time.sleep(.05); r += one(s.read(400).decode("utf-8", "replace"))
                print(f"{w} {n}: Keithley {k:.6f}", r[-70:], "|", one(cmd(f"cal dmm {k:.6f}"))[-60:], flush=True)
    if MODE in ("cal", "check"):
        bad = 0
        for v in (.3, .5, 1, 1.8, 2.5, 3.3, 4, 5, 6, 7, 8, 9, 10, 12, 13.5, 15, 15.2):
            setv(v); k = keith(); ad = one(cmd("ads", .6, None)); a3 = one(cmd("adc 3", .4)); e = (k - v) * 1000; bad += abs(e) > 1
            print(f"{v:5.2f} V: Keithley {k:.6f}  error {e:+.3f} mV | {a3[5:75]} | {ad[3:200]}", flush=True)
        print("over 1 mV:", bad, flush=True); ok = True
    print(one(cmd("cal show"))[:260], flush=True)
finally:
    for c, w in (("vout 0", .5), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .3), ("en lmr 0", .3), ("faults", .3)): print(f"[{c}]", one(cmd(c, w, None))[:110], flush=True)
