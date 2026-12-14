"""s96.py - S9.6 3 A for 5 min: board 5 V, limit 3000 mA, KP CV 2 V, Keithley 3 A fixed in series.
One line every ~10 s. Stops at any fault, any supply drop or limit lost. Ends load off, output off."""
import re, subprocess, time, serial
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
def val(c, key):
    s = line(c); i = s.find(key)
    return s[i:].split(" V")[0] if i >= 0 else s
try:
    kp("load_on", "false")
    lab("set", "keithley_2000", "function", "CURR:DC", "--confirmed")
    lab("set", "keithley_2000", "autorange_dci", "false", "--confirmed"); lab("set", "keithley_2000", "range_dci", "3", "--confirmed")
    print("Keithley range", lab("get", "keithley_2000", "range_dci"), "A", flush=True)
    for c in ("en lmr 1", "iset ma 20", "pump 1", "range auto", "vout 0", "en cos 1"): cmd(c, 0.4)
    print(line("en cos"), flush=True)
    kp("mode", "CV"); kp("cv_set", "2")
    cmd("iset ma 3000"); cmd("k1 1", 0.5); cmd("vout 5", 1.5); cmd("cmp clear")
    kp("load_on", "true"); t0 = time.time()
    print("3 A ON", flush=True)
    while time.time() - t0 < 300:
        i = float(lab("get", "keithley_2000", "fetch")) * 1e3
        ser.reset_input_buffer(); ser.write(b"adc 3\rfaults\ren cos\r"); buf = b""; last = time.time(); t1 = time.time()
        while time.time() - t1 < 1.5 and (time.time() - last < 0.08 or not buf):
            d = ser.read(4096)
            if d: buf += d; last = time.time()
        txt = buf.decode("ascii", "replace")
        m = re.search(r"IN3 LDO_VOLT\s+code\s+\d+\s+([\d.]+) V\s+OUT\+ ([\d.]+) V", txt)
        vl, vo = (f"{float(m.group(1)) / 0.153976:.3f}", m.group(2)) if m else ("?", "?")
        ok_f = "live   : none" in txt; ok_s = "EN_COS high" in txt
        print(f"{time.time() - t0:5.0f} s  I {i:7.1f} mA  OUT+ {vo} V  VLDO {vl} V  KP {lab('get', 'kunkin_kp184', 'bulk_v')} V  faults {'none' if ok_f else '?'}  LDO {'on' if ok_s else '?'}", flush=True)
        if (not ok_f and "live" in txt) or ("EN_COS low" in txt) or i < 2900:
            print("STOP:", txt.replace("\r\n", " | "), flush=True); break
        time.sleep(max(0, 10 - (time.time() - t0) % 10))
    print(line("faults"), flush=True)
finally:
    print("load off:", kp("load_on", "false"), flush=True)
    cmd("vout 0", 0.5); cmd("k1 0", 0.3); cmd("iset ma 20")
    print("output off:", line("k1"), flush=True)
