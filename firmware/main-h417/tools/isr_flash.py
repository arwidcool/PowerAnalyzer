"""isr_flash.py - no interrupt of the main core reads a table or runs code in flash.

Usage: python tools/isr_flash.py [main_v5f/firmware.elf]     exit 1 with one line per finding.
Settings, logs and updates are written while interrupts go on, and a read of the flash while a page of it is filled stops the
core for good (HW26-run-log 26.1002). irq_flash.py finds code; the tables of LowLift lay there unseen until 12-28.
Roots: every vector handler and irq_flash.py's CALLBACKS. What is an address and what a number: v3f_ram.py flash_reads().
The build runs it (tools/build.sh)."""
import bisect, collections, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from irq_flash import CALLBACKS, ROOT, ram, run
from v3f_ram import flash_reads


def main(elf):
    size, raw = {}, {}
    for line in run("nm", "-S", elf).splitlines():
        p = line.split()
        if len(p) == 4 and p[2] in "tTwW":
            raw[int(p[0], 16)], size[int(p[0], 16)] = p[3], int(p[1], 16)
    name = {a: n.replace("(anonymous namespace)", "@") for a, n in zip(raw, run("c++filt", stdin="\n".join(raw.values())).splitlines())}
    order, calls = sorted(name), collections.defaultdict(set)

    def owner(x):
        i = bisect.bisect_right(order, x) - 1
        return order[i] if i >= 0 and x < order[i] + max(size[order[i]], 2) else None

    for line in run("objdump", "-d", "--no-show-raw-insn", elf).splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+(j|b|call|tail)\S*\s+.*?([0-9a-f]+) <", line)
        if m:
            me, to = owner(int(m[1], 16)), owner(int(m[3], 16))
            if me is not None and to is not None and me != to:
                calls[me].add(to)
    seen = {a for a, n in name.items() if re.search(r"(IRQHandler|_Handler)$", n) or n.startswith(tuple(CALLBACKS))}
    todo, bad = list(seen), []
    while todo:
        a = todo.pop()
        if not ram(a):
            bad.append("%s is in flash" % name[a])
            continue
        for b in calls[a] - seen:
            seen.add(b)
            todo.append(b)
    data, n = flash_reads(elf, {raw[a] for a in seen if ram(a)})
    bad += ["%s reads %s, in flash" % d for d in data]
    for b in bad:
        print("isr_flash: " + b)
    print("isr_flash: %d functions of interrupts looked at, %d data addresses in them; %d in flash" % (len(seen), n, len(bad)))
    return 1 if bad or n == 0 else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        re.search(r"(?m)^build_dir\s*=\s*(\S+)", open(os.path.join(ROOT, "platformio.ini"), encoding="utf-8").read()).group(1), "main_v5f", "firmware.elf")))
