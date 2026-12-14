"""serlive.py PORT SECONDS OUTFILE - log a serial port to a file live, flushed on every read.

Survives the port vanishing (board or WCH-LinkE replugged): it reopens the port and keeps logging.
"""
import os
import sys
import time

import serial

port, secs, path = sys.argv[1], float(sys.argv[2]), sys.argv[3]
end = time.time() + secs
s = None
with open(path, "w", encoding="utf-8", newline="") as f:
    while time.time() < end:
        try:
            if s is None:
                s = serial.Serial(port, int(os.environ.get("SMU_BAUD", "921600")), timeout=0.2)
            d = s.read(4096)
            if d:
                f.write(d.decode("ascii", "replace"))
                f.flush()
        except (serial.SerialException, OSError):
            if s is not None:
                try:
                    s.close()
                except Exception:
                    pass
            s = None
            f.write("\n[serlive: port lost, reopening]\n")
            f.flush()
            time.sleep(0.5)
if s is not None:
    s.close()
