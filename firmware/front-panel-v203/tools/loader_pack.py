"""loader_pack.py - the panel update loader, its record and the firmware as one flash set.

PlatformIO post-build step (after size_budget), or standalone:  python tools/loader_pack.py <firmware.elf>
Writes next to the ELF:
  loader.elf      the loader, built here from src/loader (own compile, no SDK code linked)
  panel_app.bin   the firmware from BOOT_APP_ADDR, padded to 4 bytes, BOOT_TRIAL_MARK behind it: for tools/panel_update.py
  panel_full.hex  loader + record + firmware from flash 0: what tools/flash_run.sh programs
Layout and record: include/boot_map.h, read here, never copied. CRC32 as the chip's CRC unit: poly 0x04C11DB7,
start 0xFFFFFFFF, 32-bit words, no reflection, no final XOR (checked on the board by the loader's own boot check).
"""
import os
import re
import struct
import subprocess
import sys

try:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
except NameError:  # PlatformIO runs extra scripts without __file__, from the project folder
    ROOT = os.getcwd()
HOME = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
SDK = os.path.join(HOME, "packages", "framework-wch-noneos-sdk")
HIDE = {"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}


def boot_map():
    text = open(os.path.join(ROOT, "include", "boot_map.h"), encoding="utf-8").read()
    return {k: int(v, 0) for k, v in re.findall(r"#define\s+(BOOT_\w+)\s+(0x[0-9A-Fa-f]+|\d+)u", text)}


M = boot_map()


def tool(name):
    exe = os.path.join(HOME, "packages", "toolchain-riscv", "bin", "riscv-wch-elf-" + name)
    return exe + (".exe" if os.name == "nt" else "")


def run(name, *args):
    r = subprocess.run([tool(name), *args], capture_output=True, text=True, timeout=120, cwd=ROOT, **HIDE)
    if r.returncode or r.stderr.strip():
        sys.exit("loader_pack: %s: %s" % (name, (r.stderr or r.stdout).strip() or "failed"))
    return r.stdout


def build_loader(out):
    inc = [os.path.join(SDK, *p) for p in (("Peripheral", "ch32v20x", "inc"), ("Core", "ch32v20x"),
                                           ("System", "ch32v20x"))]
    elf = os.path.join(out, "loader.elf")
    run("g++", "-Os", "-march=rv32imac", "-mabi=ilp32", "-std=gnu++17", "-ffreestanding", "-fno-exceptions",
        "-fno-rtti", "-fno-threadsafe-statics", "-msmall-data-limit=0", "-mno-relax", "-ffunction-sections",
        "-fdata-sections", "-fno-tree-loop-distribute-patterns", "-Wall", "-Wextra", "-Werror",
        "-DCH32V20x_D6", "-DCH32V203C8", "-Iinclude", *[x for i in inc for x in ("-isystem", i)],
        "-nostdlib", "-nostartfiles", "-Wl,--gc-sections,--no-relax", "-Tsrc/loader/loader.ld",
        "src/loader/start.S", "src/loader/Loader.cpp", "-lgcc", "-o", elf)
    return elf


def to_bin(elf, out):
    run("objcopy", "-O", "binary", elf, out)
    return open(out, "rb").read()


TABLE = []
for i in range(256):
    c = i << 24
    for _ in range(8):
        c = ((c << 1) ^ 0x04C11DB7) if c & 0x80000000 else (c << 1)
    TABLE.append(c & 0xFFFFFFFF)


def crc32_unit(data):
    """The CRC unit fed one 32-bit word at a time (little-endian words from flash), MSB first."""
    crc = 0xFFFFFFFF
    for (w,) in struct.iter_unpack("<I", data):
        for sh in (24, 16, 8, 0):
            crc = ((crc << 8) & 0xFFFFFFFF) ^ TABLE[((crc >> 24) ^ (w >> sh)) & 0xFF]
    return crc


def ihex(blob, base):
    lines, upper = [], -1
    for off in range(0, len(blob), 16):
        addr = base + off
        if addr >> 16 != upper:
            upper = addr >> 16
            rec = bytes([2, 0, 0, 4, upper >> 8, upper & 0xFF])
            lines.append(":%s%02X" % (rec.hex().upper(), (-sum(rec)) & 0xFF))
        chunk = blob[off:off + 16]
        rec = bytes([len(chunk), (addr >> 8) & 0xFF, addr & 0xFF, 0]) + chunk
        lines.append(":%s%02X" % (rec.hex().upper(), (-sum(rec)) & 0xFF))
    lines.append(":00000001FF")
    return "\n".join(lines) + "\n"


def pack(app_elf):
    out = os.path.dirname(os.path.abspath(app_elf))
    loader = to_bin(build_loader(out), os.path.join(out, "loader.bin"))
    if len(loader) > M["BOOT_LOADER_BYTES"]:
        sys.exit("loader_pack: loader %d B, over its %d B" % (len(loader), M["BOOT_LOADER_BYTES"]))
    app = to_bin(app_elf, os.path.join(out, "panel_app.raw"))
    app += b"\xFF" * (-len(app) % 4) + struct.pack("<I", M["BOOT_TRIAL_MARK"])   # last word: it knows the trial (boot_map.h)
    if len(app) > M["BOOT_APP_BYTES"]:
        sys.exit("loader_pack: firmware %d B, over its %d B" % (len(app), M["BOOT_APP_BYTES"]))
    crc = crc32_unit(app)
    rec = struct.pack("<4I", M["BOOT_RECORD_MAGIC"], len(app), crc, ~M["BOOT_RECORD_MAGIC"] & 0xFFFFFFFF)
    full = loader.ljust(M["BOOT_RECORD_ADDR"], b"\xFF") + rec.ljust(M["BOOT_APP_ADDR"] - M["BOOT_RECORD_ADDR"], b"\xFF") + app
    open(os.path.join(out, "panel_app.bin"), "wb").write(app)
    open(os.path.join(out, "panel_full.hex"), "w").write(ihex(full, 0))
    print("loader_pack: loader %d of %d B, firmware %d B, CRC32 %08X -> panel_full.hex" %
          (len(loader), M["BOOT_LOADER_BYTES"], len(app), crc))


try:
    Import("env")  # noqa: F821  (PlatformIO)

    def _post(source, target, env):  # noqa: ARG001
        pack(env.subst("$BUILD_DIR/${PROGNAME}.elf"))

    # Every build, not only when the firmware relinks: a loader-only change must reach panel_full.hex too.
    env.AddPostAction("checkprogsize", _post)  # noqa: F821
except NameError:
    if __name__ == "__main__":
        if len(sys.argv) != 2:
            sys.exit(__doc__)
        pack(sys.argv[1])
