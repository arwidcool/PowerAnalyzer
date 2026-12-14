"""s95.py - S9.5 CC across the 30 mA mid/high range edge. 5 V, Keithley 100 mA fixed range.
(was s94e.py - S9.4 without the KP fighting: 10 V, 2 A limit, Keithley AMPS (3 A fixed) in series with the KP.
a) KP CC 0.5-1.9 A (board CV)  b) KP CV 8/6/4/2 V (board CC)  c) KP CV 8 V, board swept 6 -> 10 V one code at a time.
Ends load off, output off.)"""
import subprocess, time, serial
LAB = r"C:/Users/CIA/Documents/Lab Interface"
ser = serial.Serial("COM17", 921600, timeout=0.002)
def cmd(c, w=0.0):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); t = time.time(); b = b""
    while time.time() - t < 2.0:
        b += ser.read(4096)
        if b.endswith(b"\r\n> ") or (b"\r\n>" in b and b.endswith(b"\r\n")): break
    if w > 0.3 and time.time() - t < w: time.sleep(w - (time.time() - t))
    return b.decode("ascii", "replace")
def lab(*a):
    r = subprocess.run([LAB + "/.venv/Scripts/python.exe", "tools/labctl.py", *a], cwd=LAB, capture_output=True, text=True, timeout=15)
    return r.stdout.strip().strip('"')
def kp(k, v): return lab("set", "kunkin_kp184", k, str(v), "--confirmed")
def line(c):
    return " | ".join(l.strip() for l in cmd(c).splitlines()[1:] if l.strip() and l.strip() != ">")
def outp():
    s = line("adc 3"); i = s.find("OUT+")
    return s[i:].split(" V")[0] if i >= 0 else s
def amps(): return float(lab("get", "keithley_2000", "fetch")) * 1e3
def rng(): return line("cmp").split(" | ")[0].split(": ")[-1]
try:
    kp("load_on", "false")
    lab("set", "keithley_2000", "function", "CURR:DC", "--confirmed")
    lab("set", "keithley_2000", "autorange_dci", "false", "--confirmed"); lab("set", "keithley_2000", "range_dci", "0.1", "--confirmed")
    print("Keithley range", lab("get", "keithley_2000", "range_dci"), "A", flush=True)
    for c in ("en lmr 1", "iset ma 20", "pump 1", "range auto", "vout 0", "en cos 1"): cmd(c, 0.4)
    print(line("en cos"), flush=True)
    cmd("iset ma 50"); cmd("k1 1", 0.5); cmd("vout 5", 1.5); cmd("cmp clear")
    print("\na) KP CC through the edge, board CV 5 V, limit 50 mA", flush=True)
    kp("mode", "CC"); kp("cc_set", "0.010"); kp("load_on", "true")
    for a in (10, 20, 25, 28, 32, 35, 45, 35, 25, 10):
        kp("cc_set", a / 1000); time.sleep(0.8)
        print(f"  KP CC {a:>2} mA: I {amps():7.3f} mA  {outp()}  {rng()}", flush=True)
    print("  " + line("cmp").split(" | ")[1], flush=True)
    kp("load_on", "false"); time.sleep(0.5)
    print("\nb) KP CV 3 V, board CC, limit stepped across the edge", flush=True)
    kp("mode", "CV"); kp("cv_set", "3"); cmd("iset ma 20"); cmd("cmp clear"); kp("load_on", "true")
    for ma in (20, 25, 28, 32, 35, 40, 50, 40, 32, 28, 20):
        cmd(f"iset ma {ma}"); time.sleep(0.8)
        print(f"  limit {ma:>2} mA: I {amps():7.3f} mA  {outp()}  KP {lab('get', 'kunkin_kp184', 'bulk_v')} V  {rng()}", flush=True)
    print("  " + line("cmp").split(" | ")[1], flush=True)
    print(line("faults"), flush=True)
finally:
    print("load off:", kp("load_on", "false"), flush=True)
    cmd("vout 0", 0.5); cmd("k1 0", 0.3); cmd("iset ma 20")
    print("output off:", line("k1"), flush=True)
