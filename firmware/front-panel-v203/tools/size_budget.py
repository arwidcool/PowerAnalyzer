"""size_budget.py - flash and RAM budget of the front panel image (CH32V203C8T6: 64 KB flash, 20 KB RAM).

PlatformIO post-build step, same rules as main-h417's: prints flash and RAM use and the 10 biggest symbols, and FAILS
the build when
  - flash or RAM is over 92 %,
  - a const object over 1 KB is in the image and not on ALLOW below with a reason,
  - a RAM buffer over 4 KB is not on ALLOW_RAM below with a reason.
Standalone: python tools/size_budget.py <firmware.elf>. Light glue: it runs objdump and nm, no analysis.
"""
import os
import subprocess
import sys

LIMIT_PCT = 92  # owner 12-14: fail over 92 %
CONST_MAX = 1024
RAM_MAX = 4 * 1024  # a fifth of the chip's RAM

FLASH = (0x00002000, 56 * 1024)  # ldscripts/panel_app.ld: behind the 8 KB update loader + record
RAM = (0x20000000, 20 * 1024)

ALLOW = {}
ALLOW_RAM = {}


def tool(name):
    exe = "riscv-wch-elf-%s%s" % (name, ".exe" if os.name == "nt" else "")
    home = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
    path = os.path.join(home, "packages", "toolchain-riscv", "bin", exe)
    return path if os.path.exists(path) else exe


def run(args):
    kw = {"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}
    return subprocess.run(args, capture_output=True, text=True, timeout=60, check=True, **kw).stdout


def inside(addr, region):
    return region[0] <= addr < region[0] + region[1]


def sections(elf):
    """(name, size, addr) from size -A, allocated sections only (debug and attribute sections sit at 0, size 0 address)"""
    out = []
    for ln in run([tool("size"), "-A", elf]).splitlines():
        p = ln.split()
        if len(p) == 3 and p[0].startswith(".") and p[1].isdigit() and not p[0].startswith((".debug", ".riscv", ".comment")):
            out.append((p[0], int(p[1]), int(p[2], 0)))
    return out


# RAM sections that also take flash: their start values are copied from flash at reset.
LOADED_TO_RAM = (".data", ".highcode", ".highcode_init")


def check(elf):
    flash = ram = 0
    for name, size, addr in sections(elf):
        if inside(addr, FLASH):
            flash += size
        if inside(addr, RAM):
            ram += size
            if name in LOADED_TO_RAM:
                flash += size
    fails = []
    print("--- size budget (front panel, CH32V203C8T6) ---")
    for label, used, region in (("flash", flash, FLASH), ("RAM", ram, RAM)):
        pct = 100.0 * used / region[1]
        state = "FAIL" if pct > LIMIT_PCT else "ok"
        print("  %-5s %6d / %6d B  %5.1f %%  %s" % (label, used, region[1], pct, state))
        if pct > LIMIT_PCT:
            fails.append("%s over %d %%" % (label, LIMIT_PCT))

    syms = []
    for ln in run([tool("nm"), "-C", "-S", "--size-sort", elf]).splitlines():
        p = ln.split(None, 3)
        if len(p) == 4:
            syms.append((int(p[1], 16), p[2], p[3], int(p[0], 16)))
    syms.sort(reverse=True)
    print("  biggest symbols:")
    for size, kind, name, _ in syms[:10]:
        print("    %6d %s %s" % (size, kind, name))
    for size, kind, name, addr in syms:
        if kind in "rR" and size > CONST_MAX and name not in ALLOW:
            fails.append("const %s is %d B (over %d, not on ALLOW)" % (name, size, CONST_MAX))
        if kind in "bBdD" and inside(addr, RAM) and size > RAM_MAX and name not in ALLOW_RAM:
            fails.append("RAM %s is %d B (over %d, not on ALLOW_RAM)" % (name, size, RAM_MAX))
    for f in fails:
        print("  FAIL: " + f)
    print("  Memory %s" % ("FAIL" if fails else "PASS"))
    return not fails


if __name__ == "__main__" and len(sys.argv) > 1 and sys.argv[1].endswith(".elf"):
    sys.exit(0 if check(sys.argv[1]) else 1)

try:
    Import("env")  # noqa: F821 - PlatformIO SCons

    def _after(target, source, env):  # noqa: ARG001 - SCons: target is the ELF, source its objects
        if not check(str(target[0])):
            env.Exit(1)

    env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", _after)  # noqa: F821
except NameError:
    pass
