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
    for off, on in [(3, 47.5 + .1 * k) for k in range(32)]:
        cmd("en cos 0"); cmd("pump 1", .3); s.reset_input_buffer(); s.write(b"en cos 1\r")
        if off is not None: wait(off); s.write(b"pump 0\r")
        if on is not None: wait(on - off); s.write(b"pump 1\r")
        r = rd(.5); st = cmd("en", .3)
        why = [w for w in ("charge pump off", "charge pump voltage low", "charge pump voltage not read") if w in r]
        print(f"pump off at {off} ms, on at {on:.1f} ms: {'REFUSED: ' + r[r.index(why[0]):][:60] if why else 'no refusal'} | {'LDO ON' if 'EN_COS high' in st else 'LDO off'}", flush=True)
        if False: print("    ", r[-260:], flush=True)
finally:
    for c in ("en cos 0", "acq stop", "en lmr 0", "pump 0", "iset ma 1000", "faults"): print(f"[{c}]", cmd(c)[:140], flush=True)
