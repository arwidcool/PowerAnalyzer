"""v3f_ram.py - while V5F writes flash (a firmware update) the display core may run nothing from flash.

Usage: python tools/v3f_ram.py [main_v3f/firmware.elf]     exit 1 with one line per finding: the function and who calls it.
A fetch from flash in the middle of a page stops both cores for good, three updates in a row (HW26 12-28).
Roots: Panel::updatePass, what main()'s loop runs beside it, every interrupt handler. From there the direct calls and jumps,
and the constant data in flash those functions read (texts, tables): a load stops the cores as a fetch does. The object files'
relocations say what is an address and what only a number, the map where it went.
The build runs it (tools/build.sh). Light glue: it runs objdump, nm and c++filt through irq_flash.py."""
import bisect, collections, glob, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from irq_flash import run, ROOT

ROOTS = ["Panel::updatePass(", "SdFonts::finished(", "SdFonts::task(", "SdFile::task(", "SdIo::task(", "SdCard::task(", "UpdateScreen::scene(", "SdCard::state(", "SdCard::errors(",
         "lendRing(", "SdSpill::task(", "SdSpill::lend(", "SdSpill::used(", "Play::ringFree(", "Play::hold(", "Play::ring(", "SdIo::ringEnd(", "SdIo::wantsRing(", "SdFile::held(", "Ili9488::task(", "@::take(", "Frame::task("]   # 12-28: main()'s loop runs these too
# reached only outside an update: after it main() goes on with the rest of Panel::task()
CUT = {"SdFonts::task(": "Panel::updatePass() tells V5F it is in RAM only once SdFonts::finished()"}
# the card's own operations: the updater holds the store (WebStore::lock), and asks for one only between two pages
OWN = ("@::opMove(", "@::opRemove(", "@::opRmdir(", "@::opStat(", "@::opCreate(", "@::opMkdir(", "@::parseVbr(", "Fat32::@::parseVbr(")
RAM = 0x20000000


def flash_reads(elf, funcs):
    """(function, section) for every reference of a function in funcs (mangled) to constant data in flash"""
    top, found, seen = os.path.dirname(elf), [], 0
    text = open(glob.glob(os.path.join(top, "*.map"))[0], errors="replace").read()
    text = text[text.index("Linker script and memory map"):]
    lies = {(p.replace("\\", "/").split("/src/")[-1], s): int(a, 16) for s, a, p in re.findall(r"^ (\.\S+)\s+(0x[0-9a-f]+)\s+0x[0-9a-f]+ (\S.*\.o)$", text, re.M)}
    for o in glob.glob(os.path.join(top, "src", "**", "*.o"), recursive=True):
        obj = os.path.relpath(o, os.path.join(top, "src")).replace("\\", "/")
        sec = {m[1]: m[2] for m in re.finditer(r"^\s*\[\s*(\d+)\] (\S+)", run("readelf", "-SW", o), re.M)}
        at, body = {}, collections.defaultdict(list)   # symbol: its section; section: its functions
        for line in run("readelf", "-sW", o).splitlines():
            p = line.split()
            if len(p) == 8 and p[6] in sec:
                at[p[7]] = sec[p[6]]
                if p[3] == "FUNC":
                    body[sec[p[6]]].append((int(p[1], 16), int(p[2], 0), p[7]))
        here = None
        for line in run("readelf", "-rW", o).splitlines():
            m = re.match(r"Relocation section '\.rela(\S+)'", line)
            if m:
                here = m[1]
                continue
            m = re.match(r"([0-9a-f]+)\s+\S+\s+R_RISCV_HI20\s+\S+\s+(\S+) [+-]", line)
            if not m or here not in body:
                continue
            f = next((n for a, s, n in body[here] if a <= int(m[1], 16) < a + s), None)
            if f in funcs:
                seen += 1
                s = at.get(m[2])
                if s and s != here and 0 < lies.get((obj, s), RAM) < RAM:
                    found.append((f, "%s %s" % (obj, s)))
    return sorted(set(found)), seen


def card_pages(elf):
    """The card's write buffers that share a 64 KB page with s_away (SdCard::write() refuses them, otherPage())"""
    found = []
    for line in run("nm", "-S", elf).splitlines():
        p = line.split()
        m = re.match(r"_ZN\d+_GLOBAL__N_1\d(s_[a-z]+)E$", p[3]) if len(p) == 4 else None
        if m:
            found.append((m[1], int(p[0], 16), int(p[1], 16)))
    away = [a for n, a, s in found if n == "s_away"]
    if len(away) != 1:
        return ["(s_away not found: renamed?)"]
    bufs = [(n, a, s) for n, a, s in found if n in ("s_work", "s_back", "s_io") and s >= 0x200]
    if len(bufs) != 3:
        return ["(%d of 3 card buffers found: renamed?)" % len(bufs)]
    return ["SdIo %s" % n for n, a, s in bufs if any(x >> 16 == away[0] >> 16 for x in (a, a + s - 1))]


def main(elf):
    size, raw = {}, {}
    for line in run("nm", "-S", elf).splitlines():
        p = line.split()
        if len(p) == 4 and p[2] in "tTwW":
            raw[int(p[0], 16)], size[int(p[0], 16)] = p[3], int(p[1], 16)
        elif len(p) == 3 and p[1] in "tTwW" and not p[2].startswith((".L", "_", "$")):
            raw.setdefault(int(p[0], 16), p[2])
    name = {a: n.replace("(anonymous namespace)", "@") for a, n in zip(raw, run("c++filt", stdin="\n".join(raw.values())).splitlines())}
    order = sorted(name)

    def owner(x):
        i = bisect.bisect_right(order, x) - 1
        return order[i] if i >= 0 and x < order[i] + max(size.get(order[i], 0), 2) else None

    calls = collections.defaultdict(set)
    for line in run("objdump", "-d", "--no-show-raw-insn", elf).splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+(\S+)\s*(.*)", line)
        me = owner(int(m[1], 16)) if m else None
        if me is None:
            continue
        t = re.search(r"([0-9a-f]+) <", m[3])
        to = owner(int(t[1], 16)) if t and re.match(r"(j|b|call|tail)", m[2]) else None
        if to is not None and to != me:
            calls[me].add(to)
    why, missing = {}, []
    for r in ROOTS:
        hit = [a for a, n in name.items() if n.replace("@::", "").startswith(r) or ("::" + r.split("::")[-1]) in n and r.split("::")[0] in n]
        if not hit:
            missing.append(r)
        for a in hit:
            why[a] = "runs during an update"
    for a, n in name.items():
        if re.search(r"(IRQHandler|_Handler)$", n) and a >= RAM:
            why[a] = "interrupt"
    todo = list(why)
    while todo:
        a = todo.pop()
        if a < RAM or name[a].startswith(tuple(CUT)):
            continue
        for b in calls[a]:
            if b not in why:
                why[b] = "called by " + name[a].split("(")[0] + ", " + why[a]
                todo.append(b)
    bad = [a for a in why if a < RAM and not name[a].startswith(OWN)]
    for a in bad:
        print("v3f_ram: %s is in flash: %s" % (name[a], why[a]))
    data, seen = flash_reads(elf, {raw[a] for a in why if a >= RAM and not name[a].startswith(tuple(CUT))})
    for f, s in data:
        print("v3f_ram: %s reads %s, in flash" % (f, s))
    for r in missing:
        print("v3f_ram: no function %s...: renamed? ROOTS" % r)
    far = card_pages(elf)
    for n in far:
        print("v3f_ram: %s lies in the 64 KB page of SdCard.cpp's s_away: every write to the card from it is refused" % n)
    print("v3f_ram: %d functions looked at, %d in flash; %d data addresses in them, %d in flash" % (len(why), len(bad), seen, len(data)))
    return 1 if bad or data or missing or far else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        re.search(r"(?m)^build_dir\s*=\s*(\S+)", open(os.path.join(ROOT, "platformio.ini"), encoding="utf-8").read()).group(1), "main_v3f", "firmware.elf")))
