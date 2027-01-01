"""fw_file.py - the update file (.pafw) from the finished builds: main board, front panel, loader, loader pictures.

  python tools/fw_file.py make <main_v3f folder> <panel_v203 folder> <out.pafw>   (either folder may be "-")
  python tools/fw_file.py show <file.pafw>
Layout: include/fw_file.h. The two main parts are firmware.pau (tools/image_pack.py) cut in two, the loader part loader2.bin from there."""
import hashlib
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image_pack  # noqa: E402

BOARD = b"SMU-MAIN-V1"
KIND = {1: "display", 2: "main", 3: "panel", 4: "loader", 5: "pictures"}
HEAD, PART = 512, struct.Struct("<4I32s24s")


def version(data):
    m = re.search(rb"\d+\.\d+\.\d+\+[0-9a-z]+(-dirty)?", data)
    return (m.group(0) if m else b"unknown")[:23]


def make(main, panel, out):
    parts = []
    if main != "-":
        pau = open(os.path.join(main, "firmware.pau"), "rb").read()
        n3 = 256 + struct.unpack_from("<I", pau, 4)[0]
        ver = version(pau[20:60])
        used, room = image_pack.staging_sectors(pau[256:n3], pau[n3:]), image_pack.M["BOOT_STAGE_SECTORS"]
        if used > room:
            sys.exit("fw_file: a unit in use needs %d sectors of 8 KB for both images, it has %d" % (used, room))
        for r in image_pack.refusing(pau[256:n3], pau[n3:]):
            if r not in image_pack.LEFT_OUT:
                sys.exit("fw_file: a unit with main board %s refuses this file" % r)
            print("fw_file: a unit with main board %s refuses this file, it goes in over USB or with a programmer" % r)
        parts += [(1, pau[:n3], ver), (2, pau[n3:], ver)]
        parts.append((5, open(os.path.join(image_pack.ROOT, "src", "loader", "pics.bin"), "rb").read(), b""))
        ldr = open(os.path.join(main, "loader2.bin"), "rb").read()
        parts.append((4, ldr, str(struct.unpack_from("<I", ldr, 20)[0]).encode()))
    if panel != "-":
        app = open(os.path.join(panel, "panel_app.bin"), "rb").read()
        parts.append((3, app, version(app)))
    body, table = b"", b""
    for kind, data, ver in parts:
        data += b"\xff" * (-len(data) % 4)
        table += PART.pack(kind, HEAD + len(body), len(data), image_pack.crc(data), hashlib.sha256(data).digest(), ver)
        body += data + b"\0" * (-len(data) % 512)
    head = struct.pack("<4s3I16s40s", b"PAFW", 1, HEAD + len(body), len(parts), BOARD, parts[0][2]) + table
    head += b"\0" * (HEAD - 4 - len(head))
    head += struct.pack("<I", image_pack.crc(head))
    with open(out, "wb") as f:
        f.write(head + body)
    show(out)


def read(path):
    d = open(path, "rb").read()
    magic, fmt, size, n, board, ver = struct.unpack_from("<4s3I16s40s", d)
    if magic != b"PAFW" or fmt != 1 or len(d) != size or struct.unpack_from("<I", d, 508)[0] != image_pack.crc(d[:508]):
        sys.exit("fw_file: not a whole .pafw")
    out = []
    for i in range(n):
        kind, off, size, crc, sha, v = PART.unpack_from(d, 72 + i * PART.size)
        data = d[off:off + size]
        if image_pack.crc(data) != crc or hashlib.sha256(data).digest() != sha:
            sys.exit("fw_file: part %s is damaged" % KIND.get(kind, kind))
        out.append((kind, data, v.rstrip(b"\0").decode()))
    return board.rstrip(b"\0").decode(), ver.rstrip(b"\0").decode(), out


def show(path):
    board, ver, parts = read(path)
    print("%s: %s for %s, %d B" % (path.replace("\\", "/"), ver, board, os.path.getsize(path)))
    for kind, data, v in parts:
        print("  %-8s %7d B  %s" % (KIND.get(kind, kind), len(data), v))


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "make":
        make(*sys.argv[2:])
    elif len(sys.argv) == 3 and sys.argv[1] == "show":
        show(sys.argv[2])
    else:
        sys.exit(__doc__)
