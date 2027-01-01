"""irq_flash.py - no code an interrupt can reach, and none that runs with interrupts off, may lie in flash (V5F).

Usage: python tools/irq_flash.py [firmware.elf]     exit 1 with one line per finding: the function and who calls it.
Roots: every vector handler, the functions handed to interrupt code as a pointer (CALLBACKS: a new one goes in here) and
every call made between interrupts off and on, on any way through the function. From there the direct calls and jumps of the disassembly.
Flash code that turns interrupts off itself was there before and is not looked at.
Light glue: it runs objdump, nm and c++filt."""
import bisect, collections, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CALLBACKS = ["@::softPair(", "@::softUp(", "@::softDue(",             # Acq::watch: window DMA, TIM10, trip interrupt
             "@::onPark(", "@::onDacDone(", "@::slotDone(",           # Spi2::lend, runParked, toSlot
             "@::vsetDone(", "@::frameDone(unsigned char const*",      # Spi2::start
             "@::opDone(", "@::cb(bool, unsigned char const*", "@::probeDone(",   # I2c4::start
             "@::seqTick("]                                            # Setpoints::modeBegin: the ramp interrupt


def tool(name):
    home = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
    return os.path.join(home, "packages", "toolchain-riscv", "bin", "riscv-wch-elf-%s%s" % (name, ".exe" if os.name == "nt" else ""))


def run(name, *args, stdin=None):
    return subprocess.run([tool(name), *args], input=stdin, capture_output=True, text=True, timeout=60, check=True,
                          creationflags=0x08000000 if os.name == "nt" else 0).stdout


def ram(a):
    return 0x200A0000 <= a < 0x200C0000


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

    calls, why, code = collections.defaultdict(set), {}, collections.defaultdict(list)
    for line in run("objdump", "-d", "--no-show-raw-insn", elf).splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+(\S+)\s*(.*)", line)
        me = owner(int(m[1], 16)) if m else None
        if me is None:
            continue
        op, arg = m[2], m[3]
        t = re.search(r"([0-9a-f]+) <", arg)
        at = int(t[1], 16) if t and re.match(r"(j|b|call|tail)", op) else None
        to = owner(at) if at is not None else None
        code[me].append((int(m[1], 16), op, arg, at if to == me else None))
        if to is not None and to != me:
            calls[me].add(to)
            code[me][-1] = (int(m[1], 16), op, arg, -to)
    for me, ins in code.items():   # the ways through the function, not its lines: a call behind a jump can come after interrupts on
        if not ram(me):
            continue
        at, seen = {i[0]: k for k, i in enumerate(ins)}, set()
        todo = [k + 1 for k, i in enumerate(ins) if i[1].startswith("csrc") and "0x800" in i[2]]
        while todo:
            k = todo.pop()
            if k in seen or k >= len(ins):
                continue
            seen.add(k)
            _, op, arg, to = ins[k]
            if op.startswith("csr") and "0x800" in arg and op != "csrr" and not op.startswith("csrc"):
                continue
            if to is not None and to < 0:
                why.setdefault(-to, "called with interrupts off by " + name[me].split("(")[0])
            elif to is not None:
                todo.append(at[to])
            if not (op in ("j", "ret", "mret", "jr", "tail") or op == "jal" and arg.startswith("zero")):
                todo.append(k + 1)
    for a, n in name.items():
        if re.search(r"(IRQHandler|_Handler)$", n):
            why[a] = "interrupt"
    missing = [c for c in CALLBACKS if not any(n.startswith(c) for n in name.values())]
    for a, n in name.items():
        if n.startswith(tuple(CALLBACKS)):
            why[a] = "callback of an interrupt"
    todo = list(why)
    while todo:
        a = todo.pop()
        for b in calls[a]:
            if b not in why:
                why[b] = "called by " + name[a].split("(")[0] + ", " + why[a]
                todo.append(b)
    bad = [a for a in why if not ram(a)]
    for a in bad:
        print("irq_flash: %s is in flash: %s" % (name[a], why[a]))
    for c in missing:
        print("irq_flash: no function %s...: renamed? CALLBACKS" % c)
    print("irq_flash: %d functions, %d bytes looked at, %d in flash" % (len(why), sum(size.get(a, 0) for a in why), len(bad)))
    return 1 if bad or missing else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        re.search(r"(?m)^build_dir\s*=\s*(\S+)", open(os.path.join(ROOT, "platformio.ini"), encoding="utf-8").read()).group(1), "main_v5f", "firmware.elf")))
