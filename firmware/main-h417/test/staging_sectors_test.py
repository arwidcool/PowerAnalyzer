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
# bytes of the display part with its first page and of the main part, and the room, as the update files of the releases have them (0.2.1: its build)
SIZES = {"0.1.2": (72704, 331520, 53), "0.2.0": (98304, 357632, 56), "0.2.1": (98304, 357632, 56), "0.2.3": (98048, 357632, 56), "0.2.4": (98048, 355584, 56)}
page, bad = image_pack.M["BOOT_PAGE_BYTES"], 0


def check(ok, what):
    global bad
    bad += not ok
    print("%s  %s" % ("PASS" if ok else "FAIL", what))


check(SIZES.keys() == image_pack.RELEASED.keys(), "every release is in the list of the tools")
for r, (a, b, most) in SIZES.items():
    check(image_pack.RELEASED[r] == (-(-a // n), -(-b // n), most), "main board %s: %d + %d sectors, room for %d" % (r, -(-a // n), -(-b // n), most))
for new3, new5 in ((98048, 355584), (98048, 350976), (98304, 360448), (98560, 350976), (90112, 360704), (80000, 300000)):
    v3, v5 = b"\0" * (new3 - page), b"\0" * new5
    no = [r for r, (a, b, most) in SIZES.items() if -(-max(a, new3) // n) + -(-max(b, new5) // n) > most]
    check(no == image_pack.refusing(v3, v5), "display %d B, main %d B: refused by %s" % (new3, new5, ", ".join(no) or "none"))
    check((image_pack.staging_sectors(v3, v5) > room) == any(r != "0.1.2" for r in no), "   and the tools make %s file of it" % ("a" if image_pack.staging_sectors(v3, v5) <= room else "no"))
sys.exit(1 if bad else 0)
