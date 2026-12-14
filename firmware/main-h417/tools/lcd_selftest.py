#!/usr/bin/env python
"""PC loop self-test: lcdsim renders every screen and writes a board-style SHOT stream;
shot_rx decodes it (RGB565 and RGB666); lcd_compare must find 0 differing pixels. Also a bad CRC.
  python tools/lcd_selftest.py [LCDSIM_DIR]      default D:/pio-build/PowerAnalyzer-lcdsim"""
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lcd_compare
import shot_rx
from lcd_png import read_png, write_png

D = sys.argv[1] if len(sys.argv) > 1 else "D:/pio-build/PowerAnalyzer-lcdsim"
exe = D + "/lcdsim.exe"
scr = D + "/screens"
tmp = D + "/shot-test"
os.makedirs(scr, exist_ok=True)
os.makedirs(tmp, exist_ok=True)
names = [l.split()[0] for l in subprocess.run([exe, "--list"], capture_output=True, text=True).stdout.splitlines()]
bad = 0
for fmt in ("RGB565", "RGB666"):
    subprocess.run([exe, "--all", "--outdir", scr, "--shot", tmp + "/" + fmt, "--fmt", fmt],
                   capture_output=True, check=True, stdin=subprocess.DEVNULL)
    for n in names:
        buf = open("%s/%s.%s.bin" % (tmp, fmt, n), "rb").read()
        w, h, f, raw = shot_rx.parse_stream(buf)
        out = "%s/%s.%s.png" % (tmp, fmt, n)
        write_png(out, w, h, shot_rx.decode(w, h, f, raw))
        diff, _ = lcd_compare.compare(read_png("%s/%s.png" % (scr, n)), read_png(out))
        print("%s %-6s %dx%d differing pixels: %d" % (fmt, n, w, h, diff))
        bad += diff != 0
        if fmt == "RGB565" and n == names[0]:
            broken = bytearray(buf)
            broken[60] ^= 0x10
            try:
                shot_rx.parse_stream(bytes(broken))
                print("bad CRC NOT rejected")
                bad += 1
            except shot_rx.ShotError as e:
                print("bad CRC rejected: " + str(e))
print("SELFTEST " + ("BAD" if bad else "PASS"))
sys.exit(1 if bad else 0)
