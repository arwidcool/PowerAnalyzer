# Cold start: serial recorded from before the KORAD goes on, then commands. Power stays ON if the board goes silent. 12-16
import serial, subprocess, sys, time, threading
L = "C:/Users/CIA/Documents/Lab Interface"
def lab(*a): return subprocess.run([L + "/.venv/Scripts/python.exe", "tools/labctl.py", *a], cwd=L, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=20, creationflags=subprocess.CREATE_NO_WINDOW).stdout.strip()
N = int(sys.argv[1]) if len(sys.argv) > 1 else 1
s = serial.Serial("COM17", 921600, timeout=0.01)
def rd(w, t0):
    b = b""; t = time.perf_counter(); last = None
    while time.perf_counter() - t < w:
        x = s.read(4096)
        if x:
            if last is None: print(f"  first byte {time.perf_counter() - t0:.2f} s", flush=True)
            last = time.perf_counter(); b += x
    return b.decode("utf-8", "replace")
for k in range(N):
    print(f"--- cold start {k + 1}", flush=True)
    lab("set", "korad_ka3005ps", "output", "false", "--confirmed"); time.sleep(3); s.reset_input_buffer()
    t0 = time.perf_counter(); th = threading.Thread(target=lab, args=("set", "korad_ka3005ps", "output", "true", "--confirmed")); th.start()
    r = rd(6, t0); th.join()
    print(r if k == 0 else " ".join(l.strip() for l in r.splitlines() if "BOOT " in l or "FAULTS" in l or "reset" in l or "FAIL" in l), flush=True)
    quiet = 0
    for c in ("ver", "supply", "cal show", "faults"):
        s.reset_input_buffer(); s.write((c + "\r").encode()); a = rd(.7, time.perf_counter())
        print(f"[{c}]", " ".join(a.split())[:420] or "SILENT", flush=True); quiet += len(a) < len(c) + 4
    print("KORAD A", lab("get", "korad_ka3005ps", "iout"), flush=True)
    if quiet: print("SILENT: power left ON, state kept", flush=True); sys.exit(1)
