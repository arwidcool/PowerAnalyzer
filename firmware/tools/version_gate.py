"""version_gate.py - every new firmware that goes on a board has a higher number than the ones before (owner 12-28).

  python version_gate.py main|panel <elf> [<elf>]     refuses (exit 1) a new image with a number that was used

The same image again, or one that was on the board before, is fine: that is a second try or the way back.
"""
import hashlib
import json
import os
import re
import sys

LOG = os.environ.get("PA_FLASHED", "D:/pio-build/known-good/flashed.json")


def check(board, elfs):
    """None, or why this image must not go on the board. A new one that may is written down."""
    data = [open(p, "rb").read() for p in elfs]
    found = [re.search(rb"(\d+)\.(\d+)\.(\d+)\+[0-9a-f]{7}", d) for d in data]
    vers = {tuple(int(x) for x in m.groups()) for m in found if m}
    if len(vers) != 1:
        return "version_gate: no version, or two of them, in %s" % ", ".join(elfs)
    ver, sha = vers.pop(), hashlib.sha256(b"".join(data)).hexdigest()[:16]
    log = json.load(open(LOG)) if os.path.exists(LOG) else {}
    seen = log.setdefault(board, [])
    if any(s == sha for _, s in seen):
        return None
    top = max((tuple(v) for v, _ in seen), default=(0, 0, 0))
    if ver <= top:
        return ("REFUSED: new %s firmware with the number %d.%d.%d, the board had %d.%d.%d already. Raise "
                "FW_VERSION_PATCH in include/board_info.h and build again" % ((board,) + ver + top))
    seen.append([list(ver), sha])
    os.makedirs(os.path.dirname(LOG), exist_ok=True)
    with open(LOG, "w") as f:
        json.dump(log, f, indent=0)
    return None


if __name__ == "__main__":
    why = check(sys.argv[1], sys.argv[2:])
    if why:
        sys.exit(why)
