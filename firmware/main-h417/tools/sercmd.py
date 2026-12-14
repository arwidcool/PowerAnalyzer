"""sercmd.py PORT "cmd1" ["cmd2" ...] - send console commands, print the replies (light glue, no load).
Each command returns at its '> ' prompt (or the async line after it, e.g. adc), 1.5 s cap."""
import os
import sys, time
import serial

port, cmds = sys.argv[1], sys.argv[2:]
with serial.Serial(port, int(os.environ.get("SMU_BAUD", "921600")), timeout=0.002) as s:
    s.reset_input_buffer()
    for c in cmds:
        s.write((c + "\r").encode())
        buf, t0 = b"", time.time()
        while time.time() - t0 < 1.5:
            buf += s.read(512)
            if buf.endswith(b"\r\n> ") or (b"\r\n>" in buf and buf.endswith(b"\r\n")):
                break   # prompt, or an async line after it (adc)
        sys.stdout.write(buf.decode("ascii", "replace").replace("\r", ""))
    sys.stdout.write("\n")
