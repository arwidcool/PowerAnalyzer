"""size_budget.py - flash and code RAM budget of one core image (AGENTS.md "Flash and code RAM budget").

PlatformIO post-build step in main_v3f, main_v3f_debug and main_v5f: after the ELF is linked it prints code RAM,
data RAM and flash per region, the 10 biggest symbols, and FAILS the build when
  - code RAM (V3F RAM_CODE 64 KB, V5F ITCM 128 KB) is over 85 %,
  - the core's flash region (V3F 128 KB, V5F 256 KB) is over 85 %,
  - a const object over 1 KB is in the image and not on ALLOW below with a reason.
Standalone: python tools/size_budget.py <firmware.elf> [v3f|v5f]. Light glue: it runs objdump and nm, no analysis.
"""
import os
import re
import subprocess
import sys

LIMIT_PCT = 85
CONST_MAX = 1024

# Regions from ldscripts/CH32H417_*_shared.ld: (start, length)
CORES = {
    "v3f": {"code": (0x20100000, 64 * 1024), "flash": (0x00000000, 128 * 1024), "data": (0x20110100, 448 * 1024 - 1024)},
    "v5f": {"code": (0x200A0000, 128 * 1024), "flash": (0x00020000, 256 * 1024), "data": (0x200C0300, 256 * 1024 - 768)},
}

# Const objects over 1 KB allowed in an image, each with its reason. Nothing else may pass.
ALLOW = {
}


def tool(name):
    """riscv-wch-elf-<name> from the PlatformIO toolchain-riscv package."""
    exe = "riscv-wch-elf-%s%s" % (name, ".exe" if os.name == "nt" else "")
    home = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
    path = os.path.join(home, "packages", "toolchain-riscv", "bin", exe)
    return path if os.path.exists(path) else exe


def run(args):
    return subprocess.run(args, capture_output=True, text=True, timeout=60, check=True).stdout


def inside(addr, region):
    start, length = region
    return start <= addr < start + length


def sections(elf):
    """(name, size, vma, lma, loaded) from objdump -h"""
    out, lines = [], run([tool("objdump"), "-h", elf]).splitlines()
    for i, line in enumerate(lines):
        m = re.match(r"\s*\d+\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)", line)
        if m:
            flags = lines[i + 1] if i + 1 < len(lines) else ""
            out.append((m.group(1), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16),
                        "LOAD" in flags, "ALLOC" in flags))
    return out


def symbols(elf):
    """(size, type, name), biggest first"""
    out = []
    for line in run([tool("nm"), "-S", "-C", "--size-sort", "-r", elf]).splitlines():
        p = line.split(None, 3)
        if len(p) == 4:
            out.append((int(p[1], 16), p[2], p[3]))
    return out


def core_of(elf):
    for name, _size, vma, _lma, _load, _alloc in sections(elf):
        if name == ".highcode":
            return "v5f" if inside(vma, CORES["v5f"]["code"]) else "v3f"
    return "v3f"


def check(elf, core=None):
    core = core or core_of(elf)
    reg = CORES[core]
    secs = sections(elf)
    code = sum(s for _n, s, vma, _l, _ld, a in secs if a and inside(vma, reg["code"]))
    data = sum(s for _n, s, vma, _l, _ld, a in secs if a and inside(vma, reg["data"]))
    flash = sum(s for _n, s, _v, lma, ld, _a in secs if ld and inside(lma, reg["flash"]))
    syms = symbols(elf)
    bad = []

    def pct(used, region):
        return 100.0 * used / region[1]

    print("size_budget %s: %s" % (core.upper(), elf))
    for label, used, region in (("code RAM", code, reg["code"]), ("flash   ", flash, reg["flash"])):
        p = pct(used, region)
        print("  %s %7d of %7d B  %5.1f %%  (limit %d %%)" % (label, used, region[1], p, LIMIT_PCT))
        if p > LIMIT_PCT:
            bad.append("%s %.1f %% is over %d %%" % (label.strip(), p, LIMIT_PCT))
    print("  data RAM %7d of %7d B  %5.1f %%" % (data, reg["data"][1], pct(data, reg["data"])))
    print("  biggest symbols:")
    for size, typ, name in syms[:10]:
        print("    %7d %s %s" % (size, typ, name))
    for size, typ, name in syms:
        if typ in "rR" and size > CONST_MAX and name not in ALLOW:
            bad.append("const %s is %d B, over %d B and not on ALLOW in tools/size_budget.py" % (name, size, CONST_MAX))
    for size, typ, name in syms:
        if typ in "rR" and size > CONST_MAX and name in ALLOW:
            print("  allowed const %s %d B: %s" % (name, size, ALLOW[name]))
    if bad:
        print("size_budget %s: FAIL" % core.upper())
        for b in bad:
            print("  " + b)
        return 1
    print("size_budget %s: PASS" % core.upper())
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    sys.exit(check(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None))
else:
    Import("env")  # noqa: F821

    def _post(target, source, env):  # noqa: ARG001
        return check(str(target[0]))

    env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", env.VerboseAction(_post, "Checking the flash and code RAM budget"))  # noqa: F821
