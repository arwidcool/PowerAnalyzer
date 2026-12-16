# LDO switch-on must be refused with the charge pump off or low. The pump is switched during the self-test. K1 open, VSET 0.
import serial, time
s = serial.Serial("COM17", 921600, timeout=.01)
def rd(w):
    t = time.perf_counter(); b = b""
    while time.perf_counter() - t < w: b += s.read(4096)
    return " ".join(b.decode("utf-8", "replace").split())
def cmd(c, w=.4): s.reset_input_buffer(); s.write((c + "\r").encode()); return rd(w)
cmd("vout 0", .5); cmd("k1 0"); cmd("iset ma 100"); cmd("en lmr 1", .8)
def wait(ms):
    t = time.perf_counter()
    while time.perf_counter() - t < ms / 1000: pass
try:
    for off, on in ((None, None), (3, None), (3, 20), (3, 30), (3, 35), (3, 40), (3, 44), (3, 46), (3, 48), (3, 50), (3, 52), (3, 55)):
        cmd("en cos 0"); cmd("pump 1", .3); s.reset_input_buffer(); s.write(b"en cos 1\r")
        if off is not None: wait(off); s.write(b"pump 0\r")
        if on is not None: wait(on - off); s.write(b"pump 1\r")
        r = rd(.5); st = cmd("en", .3)
        why = [w for w in ("charge pump off", "charge pump voltage low", "charge pump voltage not read") if w in r]
        print(f"pump off at {off} ms, on at {on} ms: {'REFUSED: ' + why[0] if why else 'no refusal'} | {st[:110]}", flush=True)
        if why == [] : print("    ", r[-260:], flush=True)
finally:
    for c in ("en cos 0", "acq stop", "en lmr 0", "pump 0", "iset ma 1000", "faults"): print(f"[{c}]", cmd(c)[:140], flush=True)
