import serial, time
ser = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c, wait=1.0):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); b, t0 = b"", time.time()
    while time.time() - t0 < wait: b += ser.read(1024)
    print(b.decode("ascii", "replace").replace("\r", "").rstrip(), flush=True)
for c, w in [("en lmr 1", 1), ("iset ma 20", .5), ("range high", .5), ("en cos 1", 2.5), ("vout 5", 1.5),
             ("ads", 1), ("cal 1", 0.5), ("ads", 1), ("adc 3", .5), ("selftest", 1.5), ("cal 0", .5),
             ("ovp 6", .5), ("vout 7", 2), ("faults", .5), ("en", .5), ("ovp", .5)]:
    time.sleep(0.2); cmd(c, w)
