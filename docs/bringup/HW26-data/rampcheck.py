# HW-26: ramps after the TIM2 change. Sampler on. K1 open first, then K1 closed with the Keithley on the posts.
import re, subprocess, time, serial
LAB = r"C:\Users\CIA\Documents\Lab Interface"
s = serial.Serial("COM17", 921600, timeout=0.01)
def cmd(c, w=0.12):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w: b += s.read(4096)
    return b.decode("utf-8", "replace")
def kei():
    r = subprocess.run([LAB + r"\.venv\Scripts\python.exe", "tools/labctl.py", "get", "keithley_2000", "fetch"], cwd=LAB, capture_output=True, text=True, timeout=15, creationflags=0x08000000)
    return r.stdout.strip()[-24:]
def line(v, tag, dmm=False):
    cmd("ovp"); cmd(f"vout {v}"); time.sleep(0.7); a = cmd("adc 3"); o = cmd("ovp"); f = cmd("faults")
    m = re.search(r"OUT\+ ([\d.]+) V", a); c = re.search(r"closest (-?[\d.]+) V", o)
    print(f"## {tag} to {v:>4} V: OUT+ {m and m.group(1)} V, closest to a trip {c and c.group(1)} V, {'ok' if 'none' in f.split('counts')[0] else 'TRIP'}" + (f", Keithley {kei()}" if dmm else ""), flush=True)
try:
    for ma, rng in ((100, "auto"), (1000, "high"), (20, "auto")):
        cmd("clear"); cmd("vout 0"); cmd("range " + rng); cmd("en lmr 1", .5); cmd(f"iset ma {ma}"); r = cmd("en cos 1", .6)
        if "LDO on" not in r: raise SystemExit("## LDO not on: " + r)
        cmd("acq start", .3)
        for v in (1, 5, 0, 10, 15, 0, 14, 0): line(v, f"{rng} {ma} mA")
        cmd("acq stop"); cmd("en cos 0")
    cmd("range auto"); cmd("iset ma 100"); cmd("en cos 1", .6); print("##", " ".join(cmd("k1 1", .6).split())[:140])
    for v in (1, 5, 10, 15, 5, 0): line(v, "K1 closed", True)
finally:
    cmd("vout 0", .5); cmd("k1 0"); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0"); print("##", " ".join(cmd("en").split()), "|", " ".join(cmd("faults").split())[:110])
