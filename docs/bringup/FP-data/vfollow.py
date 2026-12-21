# Does OUT+ follow VSET? K1 stays open. Output off at the end.
import serial, time
s = serial.Serial("COM17", 921600, timeout=0.05)
def cmd(c, wait=0.6):
    s.reset_input_buffer(); s.write((c + "\r").encode()); t = time.time(); b = b""
    while time.time() - t < wait: b += s.read(4096)
    o = b.decode("ascii", "replace").replace("\r", "").strip().replace("\n", " | "); print("> " + o[:260], flush=True); return o
try:
    cmd("k1 0"); cmd("vout 0"); cmd("en lmr 1", 0.8); cmd("iset ma 100")
    cmd("adc 3", 0.4); cmd("adc 4", 0.4)
    cmd("en cos 1", 1.5); time.sleep(0.5); cmd("adc 3", 0.4)
    for code in (4413, 8602, 21171, 0):
        cmd(f"vset raw {code}", 0.6); time.sleep(0.8); cmd("adc 3", 0.4)
    cmd("faults", 0.5); cmd("spi", 0.4)
finally:
    for c in ("vout 0", "k1 0", "en cos 0", "en lmr 0"): cmd(c, 0.5)
    time.sleep(0.5); cmd("adc 3", 0.4)
