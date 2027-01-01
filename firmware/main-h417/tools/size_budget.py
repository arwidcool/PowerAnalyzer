"""size_budget.py - flash and code RAM budget of one core image.

PlatformIO post-build step in main_v3f, main_v3f_debug and main_v5f: after the ELF is linked it prints code RAM,
data RAM and flash per region, the 10 biggest symbols, and FAILS the build when
  - code RAM (V3F RAM_CODE 60 KB, V5F ITCM 128 KB) is over 97 %,
  - the core's flash region (V3F 128 KB, V5F 360 KB) is over 97 %,
  - the linker script, platformio.ini or MEMORY_MAP.md has another V5F flash end than include/boot_map.h,
  - a const object over 1 KB is in the image and not on ALLOW below with a reason.
Standalone: python tools/size_budget.py <firmware.elf> [v3f|v5f]. Light glue: it runs objdump and nm, no analysis.
"""
import os
import re
import subprocess
import sys

LIMIT_PCT = 97  # red and fail over it. Owner 12-14: 92 %, 12-27: 94 %, 12-28: 97 %
CONST_MAX = 1024

# Regions from ldscripts/CH32H417_*_shared.ld: (start, length). The V5F flash length comes from boot_map.h: use_map()
CORES = {
    "v3f": {"code": (0x20100000, 56 * 1024), "flash": (0x00002100, 128 * 1024 - 0x2100), "data": (0x20110100, 448 * 1024 - 1024 - 40 * 1024)},
    "v5f": {"code": (0x200A0000, 128 * 1024), "flash": (0x00020000, 0), "data": (0x200C0300, 256 * 1024 - 768)},
}

FLASH_BAD = []   # what use_map() found, one text each


def use_map(root):
    """The V5F flash range from include/boot_map.h, and the files that repeat it checked against it."""
    def text(*p):
        with open(os.path.join(root, *p), encoding="utf-8") as f:
            return f.read()
    m = {k: int(v, 16) for k, v in re.findall(r"#define\s+(BOOT_\w+)\s+(0x[0-9A-Fa-f]+)u", text("include", "boot_map.h"))}
    start, size = m["BOOT_V5F_ADDR"], m["BOOT_APP_END"] - m["BOOT_V5F_ADDR"]
    CORES["v5f"]["flash"] = (start, size)
    ld = re.search(r"FLASH \(rx\) : ORIGIN = (0x[0-9A-Fa-f]+), LENGTH = (\d+)K", text("ldscripts", "CH32H417_v5f_shared.ld"))
    if not ld or (int(ld.group(1), 16), int(ld.group(2)) * 1024) != (start, size):
        FLASH_BAD.append("FLASH in ldscripts/CH32H417_v5f_shared.ld is not the 0x%X-0x%X of include/boot_map.h" % (start, start + size))
    sizes = {int(x) for x in re.findall(r"(?m)^board_upload\.maximum_size\s*=\s*(\d+)", text("platformio.ini"))}
    if sizes != {size, start - m["BOOT_V3F_ADDR"]}:
        FLASH_BAD.append("board_upload.maximum_size in platformio.ini is not %d (V5F) and %d (V3F), from include/boot_map.h" %
                         (size, start - m["BOOT_V3F_ADDR"]))
    doc = text("DATA", "MEMORY_MAP.md")
    for want in ("| Flash, V5F image | 0x%X-0x%X | %d KB |" % (start, start + size - 1, size // 1024),
                 "| Flash, firmware update | 0x%X-0xEFFFF | %d KB |" % (start + size, (0xF0000 - start - size) // 1024)):
        if want not in doc:
            FLASH_BAD.append("DATA/MEMORY_MAP.md section 2 has no row '%s', from include/boot_map.h" % want)


# Const objects over 1 KB allowed in an image, each with its reason. Nothing else may pass.
ALLOW = {
    "(anonymous namespace)::kCmds": "V5F network command table with its texts: searched from flash it held the main loop and the guards up to 10 ms [V]",
}

# RAM buffers (.bss/.data) over RAM_MAX allowed, each with its reason (DATA/MEMORY_MAP.md rule 8).
RAM_MAX = 16 * 1024
ALLOW_RAM = {
    "(anonymous namespace)::s_band": "V3F LCD band buffers, two (display/Frame): replaced the 300 KB screen copy (OPT-V3F)",
    "(anonymous namespace)::s_pack": "V3F font pack from the SD card: 48 KB for the 46.6 KB FONTS.BIN (OPT-V3F, was 64 KB)",
    "(anonymous namespace)::s_playRing": "V3F clip ring, SD card to panel: 27 ms of 30 fps video (v3f/Play)",
    "(anonymous namespace)::s_acqRx": "V5F S12 acquisition RX DMA ring, 16384 frames = 20 ms at 800 kSPS (DTCM)",
    "(anonymous namespace)::s_netStreamTx": "V5F Ethernet stream send ring: 13 ms of samples until the PC acknowledges (DTCM)",
    "(anonymous namespace)::s_webWsTx": "V5F /ws/stream send ring, lent to the one WebSocket stream: 2 PAS1 frames (V5FNET, shared SRAM)",
    "(anonymous namespace)::s_webTx": "V5F port 80 send rings, 4 x 4 KB, one per web connection (V5FNET, shared SRAM)",
    "(anonymous namespace)::s_acqTx": "V5F S12 acquisition CFG word DMA ring, one per RX frame (DTCM)",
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


def used_in(secs, region, flash=False):
    """bytes of allocated sections whose run address (or load address, for flash) is in the region"""
    if flash:
        return sum(s for _n, s, _v, lma, ld, _a in secs if ld and inside(lma, region))
    return sum(s for _n, s, vma, _l, _ld, a in secs if a and inside(vma, region))


COLOR = os.environ.get("NO_COLOR") is None
GREEN, YELLOW, RED, BOLD, DIM, END = ("\033[32m", "\033[33m", "\033[31m", "\033[1m", "\033[2m", "\033[0m") if COLOR \
    else ("", "", "", "", "", "")


def tint(pct, limit):
    """green under 70 %, yellow up to the limit (97 %), red over it"""
    return RED if pct > (limit or LIMIT_PCT) else YELLOW if pct >= 70.0 else GREEN


def row(label, size, used, limit=None, note=""):
    """One line in PlatformIO's style: label [====      ]  39.8% (used X bytes from Y bytes, Z free)"""
    pct = 100.0 * used / size if size else 0.0
    fill = min(10, int(pct / 10.0 + 0.5))
    lim = ", limit %d%%" % limit if limit else ""
    c = tint(pct, limit)
    print("%-24s[%s%s%s%s] %s%5.1f%%%s (used %d bytes from %d bytes, %d free%s)%s" % (
        label + ":", c, "=" * fill, END, " " * (10 - fill), c, pct, END, used, size, size - used, lim,
        (DIM + "  " + note + END) if note else ""))


def loader_bytes(v3f_elf):
    """flash bytes of loader.elf beside the V3F ELF (tools/image_pack.py builds it on every build)"""
    elf = os.path.join(os.path.dirname(v3f_elf), "loader.elf")
    return used_in(sections(elf), (0, 8 * 1024), True) if os.path.exists(elf) else 0


def chip_summary(v3f_elf, v5f_elf):
    """Whole chip after both images are built: every block, both cores, used and free."""
    a, b = sections(v3f_elf), sections(v5f_elf)
    print(BOLD + "Whole chip, both cores" + END + DIM + " (RM 1.2.1, DATA/MEMORY_MAP.md)" + END)
    row("ITCM (V5F code)", 128 * 1024, used_in(b, (0x200A0000, 128 * 1024)), note="zero wait")
    row("DTCM (V5F data)", 256 * 1024, used_in(b, (0x200C0000, 256 * 1024)), note="zero wait, DMA ok")
    sh = (0x20100000, 512 * 1024)
    row("Shared SRAM", 512 * 1024, used_in(a, sh) + used_in(b, sh), note="V3F code+data, mailbox, retain")
    fl = (0x00000000, 960 * 1024)
    row("Flash", 960 * 1024, used_in(a, fl, True) + used_in(b, fl, True),
        note="slow, storage; 0x%X-0xEFFFF: firmware update" % sum(CORES["v5f"]["flash"]))
    row("Update loader", 8 * 1024, loader_bytes(v3f_elf), LIMIT_PCT, "USB 2.0, src/loader, runs before both images")
    total = 896 * 1024
    ram = sum(used_in(x, r) for x, r in ((b, (0x200A0000, 128 * 1024)), (b, (0x200C0000, 256 * 1024)),
                                          (a, sh), (b, sh)))
    row("All SRAM", total, ram)


# ==== opt5: names that must never run from flash: interrupt handlers and task() bodies (MEMORY_MAP rule 2) ====
HOT_NAME = re.compile(r"(IRQHandler|_Handler|^(.*::)?(?!coldTask)\w*[tT]ask\(.*\))$")   # coldTask: on events only


def hot_in_flash(elf, region):
    """functions in the flash range whose name says they are hot"""
    out = []
    for line in run([tool("nm"), "-C", elf]).splitlines():
        p = line.split(None, 2)
        if len(p) == 3 and p[1] in "tTW" and inside(int(p[0], 16), region) and HOT_NAME.search(p[2]):
            out.append(p[2])
    return out
# ==== end opt5 ====


def divides(elf):
    """functions holding a hardware divide. The V5F must have none: src/system/SoftDiv.h"""
    out, name = [], "?"
    for line in run([tool("objdump"), "-d", elf]).splitlines():
        m = re.match(r"[0-9a-f]+ <(.+)>:$", line)
        if m:
            name = m.group(1)
        elif re.search(r"\t(divu?|remu?|fdiv\.s|fsqrt\.s)\t", line) and name not in out:
            out.append(name)
    return out


def short_jumps(elf):
    """functions holding a 2 byte jump through a register, ra aside, and t0 in the library's register saves. The V5F must have none:
    include/v5f_jump.h"""
    out, name = [], "?"
    for line in run([tool("objdump"), "-d", elf]).splitlines():
        m = re.match(r"[0-9a-f]+ <(.+)>:$", line)
        if m:
            name = m.group(1)
        elif (m := re.match(r"\s*[0-9a-f]+:\s+[0-9a-f]{4}\s+(?:c\.)?jr\t(?!ra\b)(\w+)", line)) and name not in out and \
                not (m.group(1) == "t0" and re.match(r"__(riscv|cold)_save_\d+$", name)):
            out.append(name)
    return out


def check(elf, core=None):
    core = core or core_of(elf)
    reg = CORES[core]
    secs = sections(elf)
    code = used_in(secs, reg["code"])
    data = used_in(secs, reg["data"])
    flash = used_in(secs, reg["flash"], True)
    syms = symbols(elf)
    bad = list(FLASH_BAD)

    print(BOLD + "Memory map %s" % core.upper() + END + DIM + " (size_budget.py, DATA/MEMORY_MAP.md)" + END)
    if core == "v5f":
        row("Code RAM (ITCM)", reg["code"][1], code, LIMIT_PCT, "runs here, zero wait")
        row("Data RAM (DTCM)", reg["data"][1], data, None, "stack, buffers, DMA")
    else:
        row("Code RAM (shared)", reg["code"][1], code, LIMIT_PCT, "runs here")
        row("Data RAM (shared)", reg["data"][1], data, None, "stack, buffers, DMA")
    row("Flash (this image)", reg["flash"][1], flash, LIMIT_PCT, "loaded into code RAM at boot")
    # ==== opt5: V5F cold code that runs from flash (.flashcode, MEMORY_MAP rule 2) ====
    fc = sum(s for n, s, _v, _l, _ld, _a in secs if n == ".flashcode")
    if fc:
        row("  of it cold, runs there", reg["flash"][1], fc, None, ".flashcode")
        for name in hot_in_flash(elf, reg["flash"]):
            bad.append("hot code %s is in flash (.flashcode): remove PA_COLD from it" % name)
    # ==== end opt5 ====
    if core == "v5f":
        for name in divides(elf):
            bad.append("hardware divide in %s: an interrupt during it stops the V5F (src/system/SoftDiv.h)" % name)
        for name in short_jumps(elf):
            bad.append("2 byte jump through a register in %s: an interrupt at it stops the V5F (include/v5f_jump.h)" % name)
    net = used_in(secs, (0x20175D00, 40 * 1024))
    if net:
        row("Web rings (shared)", 40 * 1024, net, None, "V5FNET, V5F port 80 rings, full by design")
        if 100.0 * net / (40 * 1024) > 100:
            bad.append("V5FNET over 40 KB")
    msg = used_in(secs, (0x2010E000, 8192))
    if msg:
        row("V5F data (shared)", 8192, msg, None, "V5FMSG, the end of the V3F code RAM: web messages, update lists, logic lines")
    other = used_in(secs, (0x2017FD00, 768))
    if other:
        row("Mailbox + retain", 768, other, None, "fixed addresses")
    for label, used, region in (("code RAM", code, reg["code"]), ("flash", flash, reg["flash"])):
        p = 100.0 * used / region[1]
        if p > LIMIT_PCT:
            bad.append("%s %.1f %% is over %d %%" % (label, p, LIMIT_PCT))
    print("Biggest symbols (T code, b/d RAM, r const):")
    for size, typ, name in syms[:10]:
        print("  %8d %s %s" % (size, typ, name))
    for size, typ, name in syms:
        if typ in "rR" and size > CONST_MAX and name not in ALLOW:
            bad.append("const %s is %d B, over %d B and not on ALLOW in tools/size_budget.py" % (name, size, CONST_MAX))
        if typ in "rR" and size > CONST_MAX and name in ALLOW:
            print("  allowed const %s %d B: %s" % (name, size, ALLOW[name]))
        if typ in "bBdD" and size > RAM_MAX:
            if name in ALLOW_RAM:
                print("  allowed RAM %s %d B: %s" % (name, size, ALLOW_RAM[name]))
            else:
                bad.append("RAM buffer %s is %d B, over %d B and not on ALLOW_RAM in tools/size_budget.py" %
                           (name, size, RAM_MAX))
    if bad:
        print(RED + BOLD + "size_budget %s: FAIL" % core.upper() + END)
        for b in bad:
            print(RED + "  " + b + END)
        return 1
    print(GREEN + BOLD + "size_budget %s: PASS" % core.upper() + END)
    return 0


def quiet_check(elf, core=None):
    """The checks with only the verdict printed (the V5F sub-build: its full report comes with the V3F's)."""
    import contextlib
    import io
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = check(elf, core)
    lines = buf.getvalue().splitlines()
    if rc:
        print("\n".join(lines))
    else:
        print(lines[-1] + DIM + "  (full report after the V3F build)" + END)
    return rc


def both(build_dir, v3f_env="main_v3f", v5f_env="main_v5f"):
    """Both cores, then the whole chip: one report at the end of the build. The env pair: main_v3f / main_v5f, or the
    V3F env being built and its custom_v5f_env (main_v3f_100 / main_v5f_100)."""
    v3f = os.path.join(build_dir, v3f_env, "firmware.elf")
    v5f = os.path.join(build_dir, v5f_env, "firmware.elf")
    rc = 0
    for elf, core in ((v5f, "v5f"), (v3f, "v3f")):
        if os.path.exists(elf):
            print()
            rc |= check(elf, core)
    if os.path.exists(v3f) and os.path.exists(v5f):
        print()
        chip_summary(v3f, v5f)
    print()
    print((RED + BOLD + "Memory: FAIL" if rc else GREEN + BOLD + "Memory: PASS, both cores") + END)
    return rc


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    use_map(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    if os.path.isdir(sys.argv[1]):
        sys.exit(both(sys.argv[1]))
    sys.exit(check(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None))
else:
    Import("env")  # noqa: F821
    use_map(env.subst("$PROJECT_DIR"))  # noqa: F821

    def _post(target, source, env):  # noqa: ARG001
        return check(str(target[0]))

    def _every(target, source, env):  # noqa: ARG001
        elf = env.subst("$BUILD_DIR/${PROGNAME}.elf")
        if os.environ.get("PA_SUB_BUILD"):
            return quiet_check(elf)
        if core_of(elf) == "v3f":
            return both(env.subst("$PROJECT_BUILD_DIR"), env.subst("$PIOENV"),       # after the V5F sub-build
                        env.GetProjectOption("custom_v5f_env", "main_v5f"))  # noqa: F821
        return check(elf)

    # After PlatformIO's own RAM/Flash bars, on every build, relinked or not.
    env.AddPostAction("checkprogsize", env.VerboseAction(_every, "Checking the memory map and budget"))  # noqa: F821
