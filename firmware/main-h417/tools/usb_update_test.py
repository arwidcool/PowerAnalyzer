"""usb_update_test.py - tools/usb_update.py against a board whose loader has another flash end. No board, no model.

  python -u tools/usb_update_test.py <firmware.pau>     run by tools/loader_test.sh

A file either goes in whole or is refused before the first erase.
"""
import os
import struct
import sys
import tempfile

import image_pack
import usb_update as uu

M = image_pack.M
PAGE = M["BOOT_PAGE_BYTES"]
OLD_END = 0x60000   # BOOT_APP_END before 12-23


class Fake:
    """A loader that keeps what it is sent and refuses what lies past its own end."""

    def __init__(self, end):
        self.end, self.flash, self.erased, self.started, self.version = end, {}, 0, False, b"old"

    def control(self, typ, req, value, data=b"", length=0):
        a = value * PAGE
        if req == M["BOOT_USB_INFO"]:
            return uu.INFO.pack(M["BOOT_REC_MAGIC"], M["BOOT_USB_PROTO"], 1, 0x2000, M["BOOT_REC_ADDR"], self.end, PAGE, 0,
                                self.version, M["BOOT_LDR_VERSION"], 0)
        if req == M["BOOT_USB_START"]:
            self.started = True
        elif not M["BOOT_REC_ADDR"] <= a < self.end:
            raise OSError(0, "stall at 0x%X" % a)
        elif req == M["BOOT_USB_ERASE"]:
            self.erased += 1
        else:
            self.flash[a] = data
            if a == M["BOOT_REC_ADDR"]:
                self.version = data[4 * M["BOOT_REC_VER_WORD"]:][:31]
        return b""


def grown(d, end):
    """The update file with its V5F image filled up to flash address end, sizes and CRCs right."""
    n3 = struct.unpack_from("<I", d, 4)[0]
    v3, v5 = d[PAGE:PAGE + n3], d[PAGE + n3:]
    v5 = v5[:end - M["BOOT_V5F_ADDR"]]   # today's image is larger than the old map
    v5 += b"\xa5" * (end - M["BOOT_V5F_ADDR"] - len(v5))
    return image_pack.record(v3, v5)[0] + v3 + v5


def run(name, data, end, refused):
    f = tempfile.NamedTemporaryFile(suffix=".pau", delete=False)
    f.write(data)
    f.close()
    b, said, pages = Fake(end), None, None
    try:
        uu.write(b, f.name)
        pages = uu.load(f.name)[1]
    except SystemExit as e:
        said = str(e)
    finally:
        os.unlink(f.name)
    if refused:
        good = said is not None and refused in said and not b.erased and not b.flash
    else:
        good = said is None and b.started and b.flash == pages
    print("%s %s%s" % ("PASS" if good else "FAIL", name, ": " + said if said else ""), flush=True)
    return good


def main():
    d = open(sys.argv[1], "rb").read()
    new = M["BOOT_APP_END"]
    bad = bytearray(grown(d, OLD_END))
    bad[-1] ^= 1
    ok = [run("file of the old map, new loader", grown(d, OLD_END), new, None),
          run("largest file, new loader", grown(d, new), new, None),
          run("file of the old map, old loader", grown(d, OLD_END), OLD_END, None),
          run("largest file, old loader", grown(d, new), OLD_END, "REFUSED"),
          run("one page past the old end, old loader", grown(d, OLD_END + PAGE), OLD_END, "REFUSED"),
          run("file past the end of this map", grown(d, new + PAGE), new, "not a good update file"),
          run("file with a wrong bit", bytes(bad), new, "not a good update file")]
    print("USB_UPDATE TEST %s: %d cases" % ("PASS" if all(ok) else "FAIL", len(ok)))
    sys.exit(0 if all(ok) else 1)


if __name__ == "__main__":
    main()
