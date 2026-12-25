# zhunt.py OUT.txt N: MCU resets, output off, until the disturbed state is there, then stops and LEAVES it (zcatch.py clears it).
import sys
n = int(sys.argv[2]); sys.argv = ["x", sys.argv[1], "none", "0"]
import zcatch as c
for k in range(n):
    c.cout("reboot", 2.5); w = c.wait_boot(); d = c.state(2.0)
    c.z.say("reboot %-2d back after %4.1f s  %s" % (k + 1, w, c.fmt(d)))
    if d["bad"]: c.z.say("CAUGHT, left as it is"); sys.exit(3)
