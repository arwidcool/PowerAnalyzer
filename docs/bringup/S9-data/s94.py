"""s94.py - S9.4 CV/CC handover: 10 V, 2 A limit, KP184 in CR stepping 10 ohm -> 4 ohm. Keithley AMPS in series. Ends output and load off."""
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
def line(c):
    return " | ".join(l.strip() for l in cmd(c).splitlines()[1:] if l.strip() and l.strip() != ">")
def outp():
    s = line("adc 3"); i = s.find("OUT+")
    return s[i:].split(" V")[0] if i >= 0 else s
try:
    lab("set", "kunkin_kp184", "load_on", "false", "--confirmed")
    lab("set", "kunkin_kp184", "mode", "CR", "--confirmed")
    lab("set", "kunkin_kp184", "cr_set", "10", "--confirmed")
    print("KP mode", lab("get", "kunkin_kp184", "bulk_mode"), "set", lab("get", "kunkin_kp184", "bulk_setpoint"), flush=True)
    for c in ("en lmr 1", "iset ma 20", "pump 1", "range auto", "vout 0", "en cos 1"): cmd(c, 0.4)
    print(line("en cos"), flush=True)
    cmd("iset ma 2000"); cmd("k1 1", 0.5); cmd("vout 10", 1.5)
    print("no load:", outp(), flush=True)
    lab("set", "kunkin_kp184", "load_on", "true", "--confirmed")
    for r in (10, 8, 6, 5.5, 5.2, 5.0, 4.9, 4.8, 4.6, 4.4, 4.2, 4.0):
        lab("set", "kunkin_kp184", "cr_set", str(r), "--confirmed"); time.sleep(0.8)
        i = float(lab("get", "keithley_2000", "fetch")) * 1e3
        print(f"R {r:>4} ohm: I {i:8.1f} mA  {outp()}  KP {lab('get', 'kunkin_kp184', 'bulk_v')} V  | {line('cmp').split(' | ')[0]}", flush=True)
    print(line("faults"), flush=True)
finally:
    print("load off:", lab("set", "kunkin_kp184", "load_on", "false", "--confirmed"), flush=True)
    cmd("vout 0", 0.5); cmd("k1 0", 0.3); cmd("iset ma 20")
    print("output off:", line("k1"), flush=True)
