"""s92.py - S9.2/9.3 CC limit 1 A and 2.9 A, Keithley AMPS in series with the KP184 in CV 2 V. 5 V, iset 1/10/100 mA. Ends output off."""
import subprocess, sys, time, serial
LAB = r"C:/Users/CIA/Documents/Lab Interface"
ser = serial.Serial("COM17", 921600, timeout=0.002)
def cmd(c, w=0.0):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); t = time.time(); b = b""
    while time.time() - t < 2.0:
        b += ser.read(4096)
        if b.endswith(b"\r\n> ") or (b"\r\n>" in b and b.endswith(b"\r\n")): break
    if w > 0.3 and time.time() - t < w: time.sleep(w - (time.time() - t))
    return b.decode("ascii", "replace")
def kread():
    r = subprocess.run([LAB + "/.venv/Scripts/python.exe", "tools/labctl.py", "get", "keithley_2000", "fetch"],
                       cwd=LAB, capture_output=True, text=True, timeout=15)
    return float(r.stdout.strip().strip('"'))
def kp(*a):
    r = subprocess.run([LAB + "/.venv/Scripts/python.exe", "tools/labctl.py", *a], cwd=LAB, capture_output=True, text=True, timeout=15)
    return r.stdout.strip()
def line(c):
    return " | ".join(l.strip() for l in cmd(c).splitlines()[1:] if l.strip() and l.strip() != ">")
try:
    for c in ("en lmr 1", "iset ma 20", "pump 1", "range auto", "vout 0", "en cos 1"): cmd(c, 0.4)
    print(line("en cos"), flush=True); print(line("pump"), flush=True)
    cmd("vout 0", 0.5); cmd("iset ma 1"); cmd("k1 1", 0.5); cmd("vout 5", 1.0)
    print("load on:", kp("set", "kunkin_kp184", "load_on", "true", "--confirmed"), flush=True)
    for ma in (2900,):
        print(line(f"iset ma {ma}"), flush=True); time.sleep(2.0)
        rd = [kread() for _ in range(3)]
        print(f"iset {ma:>3} mA: Keithley {[f'{x*1e3:.4f}' for x in rd]} mA  | KP {kp('get','kunkin_kp184','bulk_v')} V | {line('adc 3')} | {line('adc 2')} | {line('cmp').split(' | ')[0]}", flush=True)
    print(line("faults"), flush=True)
finally:
    print("load off:", kp("set", "kunkin_kp184", "load_on", "false", "--confirmed"), flush=True)
    cmd("vout 0", 0.5); cmd("k1 0", 0.3); cmd("iset ma 20")
    print("output off:", line("k1"), flush=True)
