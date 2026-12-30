"""usb_requests.py - many control requests over USB while the sample stream runs: one that is not answered at once counts.

Usage: python tools/usb_requests.py [seconds]     exit 1 with one line per bad one. Put a page with the stream on beside it.
A PC sends about 35 of these at each connection. Until 0.1.52 one in 150 was never finished (HW26-run-log 26.1464), and 3 of
195 starts were without network and console."""
import sys, time

import usb_test

ASK = [(1, 0, 0, 18), (3, 1, 0x409, 255), (3, 2, 0x409, 255), (3, 3, 0x409, 255), (15, 0, 0, 50)]   # device, 3 texts, BOS

d, t0, n, bad, worst = usb_test.open_one(), time.time(), 0, 0, 0.0
last = t0
while time.time() - t0 < float(sys.argv[1] if len(sys.argv) > 1 else 60) and bad < 3:
    a = time.time()
    r = d.descriptor(*ASK[n % len(ASK)])
    dt, n = time.time() - a, n + 1
    worst = max(worst, dt)
    if not r or dt > 1.0:
        bad += 1
        print("%.1f s, request %d: %s after %.2f s" % (a - t0, n, "answered" if r else "no answer", dt), flush=True)
    if time.time() - last > 10:
        last = time.time()
        print("%.0f s, %d requests, %d bad" % (last - t0, n, bad), flush=True)
print("%d requests, %d bad, longest %.1f ms" % (n, bad, worst * 1000), flush=True)
sys.exit(1 if bad else 0)
