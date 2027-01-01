"""staging_sectors_test.py - an update file the tools make goes into every unit in use. A unit stages the larger of its own and the new
image for each core (net/FwUpdate.cpp), so the display part must not grow past that of any release while the main part is as large."""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import image_pack  # noqa: E402

n, room = image_pack.M["BOOT_SECTOR"], image_pack.M["BOOT_STAGE_SECTORS"]
src = open(os.path.join(ROOT, "src", "net", "FwUpdate.cpp"), encoding="utf-8").read()
assert re.search(r"s_n3 = \(\(n3 > o3 \? n3 : o3\)", src) and re.search(r"s_n5 = \(\(n5 > o5 \? n5 : o5\)", src), "the unit counts in another way"
# release 0.2.3: display part 98,048 B with its first page, main part 357,632 B
old3, old5, page = 98048, 357632, image_pack.M["BOOT_PAGE_BYTES"]
bad = 0
for new3, new5 in ((98048, 350976), (98304, 360448), (98560, 350976), (90112, 360704), (80000, 300000)):
    unit = -(-max(old3, new3) // n) + -(-max(old5, new5) // n)
    tool = image_pack.staging_sectors(b"\0" * (new3 - page), b"\0" * new5)
    ok = (unit > room) == (tool > room)
    bad += not ok
    print("%s  display %d B, main %d B: the unit stages %d, the tools count %d of %d" % ("PASS" if ok else "FAIL", new3, new5, unit, tool, room))
sys.exit(1 if bad else 0)
