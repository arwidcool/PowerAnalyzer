"""image_pack.py - one flash set from a V3F + V5F ELF pair: update loader, image record, both images.

  python tools/image_pack.py <main_v3f.elf> <main_v5f.elf> <out folder>

Writes to the out folder:
  loader.elf     the USB update loader, built here from src/loader (its own small compile, no SDK code linked)
  flash_v3f.hex  0x00000: loader, record, V3F image as one block. For the programmer
  flash_v5f.hex  0x20000: V5F image. For the programmer
  firmware.pau   record + V3F + V5F, for tools/usb_update.py
  loader2.bin    the same loader as the second one (BOOT_LDR2_ADDR), for tools/fw_file.py
Prints the two files the programmer writes, V5F first. An ELF pair from before the loader (V3F linked at 0) is printed
back as it is: it runs without a loader. Layout: include/boot_map.h, read here, never copied.
"""
import os
import re
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOME = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
SDK = os.path.join(HOME, "packages", "framework-wch-noneos-sdk")
HIDE = {"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}


def boot_map():
    text = open(os.path.join(ROOT, "include", "boot_map.h"), encoding="utf-8").read()
    return {k: int(v, 0) for k, v in re.findall(r"#define\s+(BOOT_\w+)\s+(0x[0-9A-Fa-f]+|\d+)u", text)}


M = boot_map()


def run(tool, *args):
    exe = os.path.join(HOME, "packages", "toolchain-riscv", "bin", "riscv-wch-elf-" + tool)
    r = subprocess.run([exe + (".exe" if os.name == "nt" else ""), *args], capture_output=True, text=True, timeout=60,
                       cwd=ROOT, **HIDE)
    if r.returncode or r.stderr.strip():
        sys.exit("image_pack: %s: %s" % (tool, r.stderr.strip() or "failed"))


def build_loader(out):
    inc = [os.path.join(SDK, *p) for p in (("Peripheral", "ch32h417", "inc"), ("Core", "ch32h417"),
                                           ("System", "ch32h417", "v3f"), ("Debug", "ch32h417"))]
    elf = os.path.join(out, "loader.elf")
    run("g++", "-Os", "-march=rv32imac_xw", "-mabi=ilp32", "-std=gnu++17", "-ffreestanding", "-fno-exceptions",
        "-fno-rtti", "-fno-threadsafe-statics", "-msmall-data-limit=256", "-fno-jump-tables", "-msave-restore",
        "-fno-inline-small-functions", "-fno-inline-functions-called-once", "-ffunction-sections",
        "-fdata-sections", "-fno-tree-loop-distribute-patterns", "-Wall", "-Wextra", "-Werror", "-DCH32H417",
        "-DCore_V3F", "-Iinclude", "-Isrc", *[x for i in inc for x in ("-isystem", i)], "-nostdlib", "-nostartfiles",
        "-Wl,--gc-sections", "-Tsrc/loader/loader.ld", "src/loader/start.S", "src/loader/Loader.cpp",
        "-lgcc", "-o", elf)
    return elf


def image(elf):
    """(address, bytes): what the ELF puts in flash, gaps 0xFF, padded to whole program pages."""
    d = open(elf, "rb").read()
    phoff, = struct.unpack_from("<I", d, 28)
    size, num = struct.unpack_from("<HH", d, 42)
    segs = []
    for i in range(num):
        typ, off, _va, pa, filesz = struct.unpack_from("<5I", d, phoff + i * size)
        if typ == 1 and filesz:
            segs.append((pa, d[off:off + filesz]))
    base, end = min(a for a, _ in segs), max(a + len(b) for a, b in segs)
    if end > 0xF0000:
        sys.exit("image_pack: %s loads outside the flash" % elf)
    page = M["BOOT_PAGE_BYTES"]
    buf = bytearray(b"\xff" * ((end - base + page - 1) // page * page))
    for a, b in segs:
        buf[a - base:a - base + len(b)] = b
    return base, bytes(buf)


def _table():
    t = []
    for i in range(256):
        c = i << 24
        for _ in range(8):
            c = ((c << 1) ^ 0x04C11DB7 if c & 0x80000000 else c << 1) & 0xFFFFFFFF
        t.append(c)
    return t


_T = _table()


def crc(data):
    """The chip's CRC unit: 32-bit words, polynomial 0x04C11DB7, start 0xFFFFFFFF, no final XOR (RM chapter 5)."""
    c = 0xFFFFFFFF
    for (w,) in struct.iter_unpack("<I", data):
        c ^= w
        for _ in range(4):
            c = ((c << 8) & 0xFFFFFFFF) ^ _T[c >> 24]
    return c


def symbols(elf, *names):
    exe = os.path.join(HOME, "packages", "toolchain-riscv", "bin", "riscv-wch-elf-nm" + (".exe" if os.name == "nt" else ""))
    out = subprocess.run([exe, elf], capture_output=True, text=True, timeout=60, check=True, **HIDE).stdout
    found = {p[2]: int(p[0], 16) for p in (line.split() for line in out.splitlines()) if len(p) == 3}
    return [found[n] for n in names]


def second_loader(elf, flash):
    """Head and RAM image for BOOT_LDR2_ADDR (src/loader/start.S and loaderPick() read it)."""
    lma, start, end, bss, entry = symbols(elf, "_ram_lma", "_ram_start", "_ram_end", "_bss_end", "loaderEntry")
    code = flash[lma:lma + end - start]
    if len(code) > M["BOOT_LDR2_CODE"]:
        sys.exit("image_pack: the loader is too large for the second place: %d B" % len(code))
    body = struct.pack("<5I", M["BOOT_LDR_MAGIC"], len(code), bss, entry, M["BOOT_LDR_VERSION"])
    body += b"\0" * (M["BOOT_PAGE_BYTES"] - 4 - len(body)) + code
    return struct.pack("<I", crc(body)) + body


# Every main board firmware a release had: sectors of its display and its main part, and how many it can stage. A unit stages the larger of its own
# and the new one for each core, so a build with one more in either is refused by it ("Firmware too large."), whatever its sum. A new release goes in here.
RELEASED = {"0.1.2": (9, 41, 53), "0.2.0": (12, 44, 56), "0.2.1": (12, 44, 56), "0.2.3": (12, 44, 56), "0.2.4": (12, 44, 56)}
LEFT_OUT = {"0.1.2"}   # has less room than any firmware since needs: takes this one over USB or with a programmer


def staged(v3f, v5f, release):
    """Sectors a unit with this release stages for these images"""
    n, (d, m, _) = M["BOOT_SECTOR"], RELEASED[release]
    return max(d, -(-(M["BOOT_PAGE_BYTES"] + len(v3f)) // n)) + max(m, -(-len(v5f) // n))


def staging_sectors(v3f, v5f):
    """The most of them any release needs"""
    return max(staged(v3f, v5f, r) for r in RELEASED if r not in LEFT_OUT)


def refusing(v3f, v5f):
    """The releases that do not take these images over the app"""
    return [r for r in RELEASED if staged(v3f, v5f, r) > RELEASED[r][2]]


def record(v3f, v5f):
    m = re.search(rb"\d+\.\d+\.\d+\+[0-9a-z]+(-dirty)?", v5f)   # FW_BUILD_STR, as `ver` prints it
    text = (m.group(0) if m else b"unknown")[:39]
    body = struct.pack("<5I40s", M["BOOT_REC_MAGIC"], len(v3f), crc(v3f), len(v5f), crc(v5f), text)
    assert len(body) == 4 * (M["BOOT_REC_WORDS"] - 1)
    body += struct.pack("<I", crc(body))
    return body + b"\xff" * (M["BOOT_PAGE_BYTES"] - len(body)), text.decode()


def write_hex(path, base, data):
    def line(typ, addr, b):
        r = bytes([len(b), addr >> 8 & 255, addr & 255, typ]) + b
        return ":" + (r + bytes([-sum(r) & 255])).hex().upper() + "\n"
    with open(path, "w", newline="\n") as f:
        high = -1
        for o in range(0, len(data), 16):
            a = base + o
            if a >> 16 != high:
                high = a >> 16
                f.write(line(4, 0, struct.pack(">H", high)))
            f.write(line(0, a & 0xFFFF, data[o:o + 16]))
        f.write(line(1, 0, b""))


def pack(v3f_elf, v5f_elf, out):
    """Returns the two files the programmer writes, and a one-line summary."""
    a3, v3f = image(v3f_elf)
    a5, v5f = image(v5f_elf)
    if a3 == 0:
        return (v5f_elf, v3f_elf), "image_pack: pair from before the update loader, used as it is"
    if a3 != M["BOOT_V3F_ADDR"] or a5 != M["BOOT_V5F_ADDR"] or a3 + len(v3f) > a5 or a5 + len(v5f) > M["BOOT_APP_END"]:
        sys.exit("image_pack: images at 0x%X (%d B) and 0x%X (%d B) do not fit include/boot_map.h" %
                 (a3, len(v3f), a5, len(v5f)))
    os.makedirs(out, exist_ok=True)
    a0, loader = image(build_loader(out))
    if a0 != 0 or len(loader) > M["BOOT_LOADER_BYTES"]:
        sys.exit("image_pack: the loader is %d B at 0x%X" % (len(loader), a0))
    with open(os.path.join(out, "loader2.bin"), "wb") as f:
        f.write(second_loader(os.path.join(out, "loader.elf"), loader))
    used = staging_sectors(v3f, v5f)
    if used > M["BOOT_STAGE_SECTORS"]:
        print("image_pack: WARNING: both images need %d sectors, the staging area has %d. This build can only go in by programmer or "
              "USB, tools/fw_file.py refuses it" % (used, M["BOOT_STAGE_SECTORS"]), file=sys.stderr)
    rec, text = record(v3f, v5f)
    hexes = os.path.join(out, "flash_v5f.hex"), os.path.join(out, "flash_v3f.hex")
    write_hex(hexes[0], a5, v5f)
    write_hex(hexes[1], 0, loader + b"\xff" * (M["BOOT_REC_ADDR"] - len(loader)) + rec + v3f)
    with open(os.path.join(out, "firmware.pau"), "wb") as f:
        f.write(rec + v3f + v5f)
    return hexes, "image_pack: %s, loader %d B, V3F %d B, V5F %d B, staging %d of %d sectors, update file %s" % (
        text, len(loader), len(v3f), len(v5f), used, M["BOOT_STAGE_SECTORS"], os.path.join(out, "firmware.pau").replace("\\", "/"))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    if os.path.basename(os.path.normpath(sys.argv[3])) == "flash":   # the set that goes on the board now
        sys.path.insert(0, os.path.join(os.path.dirname(ROOT), "tools"))
        import version_gate
        why = version_gate.check("main", sys.argv[1:3])
        if why:
            sys.exit(why)
    files, note = pack(*sys.argv[1:])
    print(note, file=sys.stderr)
    print("\n".join(os.path.abspath(f).replace("\\", "/") for f in files))
