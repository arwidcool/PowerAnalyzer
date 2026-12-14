import serial, time
ser = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(0.15)
    return ser.read(512).decode("ascii", "replace").replace("\r", "").strip().splitlines()
for i in range(1, 11):
    cmd("k1 0"); time.sleep(0.85)
    r = cmd("k1 1"); print(i, " ".join(l.strip() for l in r if "refused" in l or "K1" in l) or "closed", flush=True); time.sleep(0.85)
print(cmd("k1"))
