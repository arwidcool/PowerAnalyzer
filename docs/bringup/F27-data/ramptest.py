# F27 ramp test: the VSET ramp follows the current limit, no fold trip. Keithley DCV on the posts, KP184 load.
import serial, time, subprocess
if hasattr(subprocess, "CREATE_NO_WINDOW"):  # owner 12-15: no console windows popping up, every child runs headless
    _P = subprocess.Popen.__init__
    def _np(self, *a, **k):
        k["creationflags"] = k.get("creationflags", 0) | subprocess.CREATE_NO_WINDOW
        _P(self, *a, **k)
    subprocess.Popen.__init__ = _np
L = "C:/Users/CIA/Documents/Lab Interface"
PY = L + "/.venv/Scripts/python.exe"
def lab(*a):
    r = subprocess.run([PY, "-u", "tools/labctl.py", *a], cwd=L, capture_output=True, text=True, timeout=20)
    return r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr.strip()[-200:]
def kth(): return lab("get", "keithley_2000", "fetch")
s = serial.Serial("COM17", 921600, timeout=0.05)
def cmd(c, wait=0.6):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.time(); b = b""
    while time.time() - t < wait: b += s.read(4096)
    out = b.decode("ascii", "replace").replace("\r", "").strip()
    print("> " + out.replace("\n", " | "), flush=True)
    return out
def step(label, v, settle=1.0):
    out = cmd("vout " + v, 0.8); time.sleep(settle)
    print(f"{label}: keithley {kth()}  load I {lab('get','kunkin_kp184','i_meas')}", flush=True)
    f = cmd("faults", 0.5)
    if "FOLD" in out or "ilim_trip" in f.split("counts")[0]:
        print(f"{label}: TRIP", flush=True)
def off():
    print("load off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
    cmd("vout 0", 0.3); cmd("k1 0", 0.3); cmd("en cos 0", 0.3); cmd("en lmr 0", 0.3)
try:
    print("keithley before:", kth(), " load on:", lab("get", "kunkin_kp184", "load_state"), flush=True)
    cmd("clear", 0.3)
    cmd("en lmr 1", 0.8); cmd("iset ma 20"); cmd("range high"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    print("--- A: 20 mA limit, no load", flush=True)
    step("A 0->10", "10"); step("A 10->1", "1"); step("A 1->10", "10"); step("A 10->0", "0")
    print("--- B: 100 mA limit, no load", flush=True)
    cmd("iset ma 100"); step("B 0->10", "10"); step("B 10->0", "0")
    print("--- C: 20 mA limit, load CC 10 mA", flush=True)
    cmd("iset ma 20")
    print("load mode CC:", lab("set", "kunkin_kp184", "mode", "CC"), " set 10 mA:", lab("set", "kunkin_kp184", "cc_set", "0.010"), flush=True)
    print("load on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
    step("C 0->5", "5"); step("C 5->10", "10"); step("C 10->0", "0")
    cmd("fold", 0.5); cmd("faults", 0.5)
finally:
    off(); time.sleep(0.5); print("after off: keithley", kth(), flush=True); cmd("faults", 0.5)
