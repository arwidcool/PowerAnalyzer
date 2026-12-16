"""Runs on the lab PC: one command per stdin line to the Keithley, one reply line per query. No SetCommState (CH340 note)."""
import ctypes, sys, time, serial.win32 as w
h = w.CreateFile("\\\\.\\" + sys.argv[1], w.GENERIC_READ | w.GENERIC_WRITE, 0, None, w.OPEN_EXISTING, w.FILE_ATTRIBUTE_NORMAL, None)
if h == w.INVALID_HANDLE_VALUE: print("OPENFAIL", ctypes.GetLastError(), flush=True); sys.exit(1)
t = w.COMMTIMEOUTS(); t.ReadIntervalTimeout = 0xFFFFFFFF; t.ReadTotalTimeoutMultiplier = 0xFFFFFFFF; t.ReadTotalTimeoutConstant = 20; t.WriteTotalTimeoutConstant = 1000
w.SetCommTimeouts(h, ctypes.byref(t)); buf = ctypes.create_string_buffer(4096); n = ctypes.c_ulong()
w.ReadFile(h, buf, 4096, ctypes.byref(n), None); print("READY", flush=True)
for line in sys.stdin:
    c = line.strip()
    if not c: continue
    for ch in c.encode() + b"\n":
        w.WriteFile(h, bytes([ch]), 1, ctypes.byref(n), None); e = time.perf_counter() + .0015
        while time.perf_counter() < e: pass
    if "?" in c:
        out = b""; t0 = time.time()
        while not out.endswith(b"\n") and time.time() - t0 < 60:
            w.ReadFile(h, buf, 4096, ctypes.byref(n), None); out += buf.raw[:n.value]
        print(out.decode(errors="replace").strip() or "TIMEOUT", flush=True)
    else: print("OK", flush=True)
w.CloseHandle(h)
