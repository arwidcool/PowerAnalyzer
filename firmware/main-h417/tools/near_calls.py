"""near_calls.py - smaller code in flash, the code in RAM as it was. A step between the compiler and the assembler.

1. Far calls out of flash made near.

Flash and RAM lie 512 MB apart: a call from one to the other takes 8 B, a call inside flash 4 B. Cold code (PA_COLD) calls
the same few RAM functions again and again (millis, memcpy, the divide). Here such a call goes to a jump of 8 B in flash that
goes on to the function: one per function in the whole image, with one jump more on the way. Only calls in .text.cold and
.text.unlikely sections change; RAM code is assembled as the compiler wrote it.

2. Cold functions with the register saves as a call (-msave-restore) and no register saved round a call by its caller, in files
whose other functions must not have it. The compiler has these options per file only. So it runs twice, and each PA_COLD function is taken from the second run. Both runs
decide the same up to the machine code, the strings and the list of functions are compared, and -fno-ipa-ra makes every call
keep to the standard registers. A file where something differs stays as the first run has it, and says so.

3. V5F: const tables up to 60 B that only cold code reads go into flash with it, out of the data RAM.

4. V5F: the printf texts in half the room (tools/fmt_pack.py).

5. V5F: a run of instructions that cold code has again and again stands in flash once (tools/outline.py).

  g++ -wrapper python,tools/near_calls.py,=<hash> ...    tools/extra_flags.py: every file of ours, both cores
  python tools/near_calls.py scan <firmware.elf> [...]   writes tools/near_calls.txt: the RAM functions of other files that
                                                         flash code calls 3 times or more. Stale: costs bytes, nothing else
"""
import calendar
import collections
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fmt_pack
import outline

LIST = os.path.join(HERE, "near_calls.txt")
HIDE = {"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}
COLD = re.compile(r"\.text\.(cold|unlikely)\b")   # what ldscripts/*.ld put into .flashcode
# In flash though an interrupt, or code with interrupts off, reaches them (tools/irq_flash.py finds them): not one jump more
AS_IS = re.compile(r"hsEpInit|unplugged|newParts|phyOff|rxStop|8PdPolicy(6detach|3rec|4lose|5enter)|6PdLink5reset|5DebugL?(4emit|6printf)")
SECTION = re.compile(r"\s*\.(?:section\s+([^\s,]+)|(text|data|bss)\b)")
CALL = re.compile(r"\t(call|tail)\t(t0,)?([A-Za-z_.$][\w.$]*)$")
LABEL = re.compile(r"([A-Za-z_.$][\w.$]*):")
WEAK = re.compile(r"\s*\.(?:weak|globl|global)\s+(\S+)")


def read(path):
    with open(path, encoding="utf-8", errors="surrogateescape", newline="") as f:
        return f.read().replace("\r\n", "\n")


def write(path, text):
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="\n") as f:
        f.write(text)


def rewrite(text, known):
    lines = text.split("\n")
    where, public, uses, cold, sec, me = {}, set(), collections.Counter(), [], ".text", ""
    for i, line in enumerate(lines):
        m = SECTION.match(line)
        if m:
            sec = m[1] or "." + m[2]
        elif (m := re.match(r"\t\.type\t(\S+), @function$", line)):
            me = m[1]
        elif (m := LABEL.match(line)):
            where[m[1]] = sec
        elif (m := WEAK.match(line)):
            public.add(m[1])
        elif COLD.match(sec) and not AS_IS.search(me) and (m := CALL.match(line)):
            uses[m[3]] += 1
            cold.append((i, m))
    jumps = {}
    for i, m in cold:
        f = m[3]
        if re.match(r"__riscv_(save|restore)_\d+$", f):
            lines[i] = "\t%s\t%s%s" % (m[1], m[2] or "", f.replace("__riscv_", "__cold_"))
            continue
        if m[2] or COLD.match(where.get(f, "")):
            continue
        local = f in where and f not in public
        if f in known and not local or f in where and uses[f] >= 3:
            jumps[f] = "__near_%s%s" % ("L_" if local else "", f.replace(".", "_"))
            lines[i] = "\t%s\t%s" % (m[1], jumps[f])
    for f, n in jumps.items():
        if n.startswith("__near_L_"):
            lines.append("\t.section\t.text.cold.near.%s,\"ax\",@progbits" % n)
        else:
            lines += ["\t.section\t.text.cold.near.%s,\"axG\",@progbits,%s,comdat" % (n, n), "\t.weak\t" + n, "\t.hidden\t" + n]
        lines += ["\t.align\t1", "\t.type\t%s, @function" % n, n + ":", "\ttail\t" + f, "\t.size\t%s, .-%s" % (n, n)]
    return "\n".join(lines) + "\n"


def functions(text):
    """name: (start, end) of each function that is in .text.cold as a whole"""
    found, sec, begin = {}, "", None
    for m in re.finditer(r"^\t(?:\.section\t([^\s,]+).*|\.(text)|\.type\t(\S+), @function|\.size\t(\S+), \.-\S+)\n", text, re.M):
        if m[1] or m[2]:
            sec = m[1] or ".text"
        elif m[3]:
            begin = (m[3], m.start(), sec)
        elif begin and begin[0] == m[4]:
            if begin[2].startswith(".text.cold") and not m[4].endswith(".cold") and not AS_IS.search(m[4]):
                found[m[4]] = (begin[1], m.end())
            begin = None
    return found


def named(text):
    """The strings and the data anchors both runs refer to by number"""
    return re.findall(r"^(\.LC\d+):\n((?:\t\..*\n)+)", text, re.M), \
        re.findall(r"^\t\.set\t(\.LANCHOR\d+,.*)\n((?:\t\..*\n)*\S+:)", text, re.M)


def merge(one, two):
    """one, with its cold functions as two has them. None: not the same functions or strings"""
    a, b = functions(one), functions(two)
    every = lambda t: re.findall(r"^\t\.type\t(\S+), @function$", t, re.M)
    if every(one) != every(two) or list(a) != list(b) or named(one) != named(two):
        return None
    number = {n: k for k, n in re.findall(r"^\t\.file (\d+) (.*)$", one, re.M)}   # the line numbers' files, as the first run counts them
    there = {k: number.get(n) for k, n in re.findall(r"^\t\.file (\d+) (.*)$", two, re.M)}
    out, at = [], 0
    for f, (s, e) in a.items():
        body = re.sub(r"\.L(?!C\d|ANCHOR)(?=[A-Z]*\d)", ".Lsmall_", two[b[f][0]:b[f][1]])
        mine = re.findall(r"^(\.L[A-Z]*\d+):", one[s:e], re.M)   # the debug data of the first run names them: all at the start
        body = re.sub(r"^\t\.loc (\d+)(.*)\n", lambda m: "\t.loc %s%s\n" % (there[m[1]], m[2]) if there.get(m[1]) else "", body, flags=re.M)
        head, tail = body.split("\n" + f + ":\n", 1)
        body = head + "\n" + f + ":\n" + "".join(x + ":\n" for x in mine if not x.startswith(".LFE")) + tail + \
            "".join(x + ":\n" for x in mine if x.startswith(".LFE"))
        out += [one[at:s], body]
        at = e
    text = "".join(out) + one[at:]
    views = set(re.findall(r"\.LVU\d+", text)) - set(re.findall(r"view (\.LVU\d+)", text))
    return text + "".join("\t.set\t%s,0\n" % v for v in sorted(views))


def cold_tables(text):
    """Const objects of 9 to 63 B that only cold code reads: out of the data RAM, into flash"""
    use, sec = collections.defaultdict(set), ".text"
    alias = {a: f for a, f in re.findall(r"^\t\.set\t(\.LANCHOR\d+),\. \+ 0\n(?:\t\..*\n)*(\S+):", text, re.M)}
    for line in text.split("\n"):
        m = SECTION.match(line)
        if m:
            sec = m[1] or "." + m[2]
        elif line[:1] == "\t" and not sec.startswith(".debug") and not re.match(r"\t\.(type|size|set|globl|weak)\b", line):
            for s in re.findall(r"[A-Za-z_.$][\w.$]*", line):
                use[alias.get(s, s)].add(bool(COLD.match(sec)) or sec.startswith(".rodata.cold"))
    def move(m):
        s = m[2]
        return "%s.rodata.cold.data.%s%s" % (m[1], s, m[3]) if use[s] == {True} and 8 < int(m[4]) < 64 and "\t.globl\t" + s + "\n" not in text \
            else m[0]
    return re.sub(r"^(\t\.section\t)\.rodata\.([^\s,]+)(,\"a\"\n(?:\t\.(?:align|set|type)\t.*\n)*\t\.size\t\2, (\d+)\n)", move, text, flags=re.M)


def compile_twice(cmd):
    # one clock for both runs: __TIME__ went on by a second between them, and App.cpp stayed as large as it was. As local time
    os.environ.setdefault("SOURCE_DATE_EPOCH", str(calendar.timegm(time.localtime())))
    out = cmd[cmd.index("-o") + 1] if "-o" in cmd else ""
    fold = bool(out) and "Core_V5F" in cmd
    r = subprocess.run(cmd + (["-fdump-tree-gimple=" + out + "3"] if fold else []), **HIDE).returncode
    dump = ""   # a file without functions gets none
    if fold and os.path.exists(out + "3"):
        dump = read(out + "3")
        os.remove(out + "3")
    if r or not out:
        return r
    first = text = read(out)
    if functions(text):
        again = out + "2"
        r = subprocess.run([again if a == out else "-msave-restore" if a == "-mno-save-restore" else a for a in cmd] +
                           ["-fno-jump-tables", "-fno-caller-saves"], stderr=subprocess.DEVNULL, **HIDE).returncode
        text = None if r else merge(text, read(again))
        if os.path.exists(again):
            os.remove(again)
        if text is None:
            print("near_calls: %s: two runs differ, cold code not made smaller" % next((a for a in cmd if a.endswith(".cpp")), "?"), file=sys.stderr)
            text = first
    if "Core_V5F" in cmd:   # the V3F's tables lie in its code RAM, which has room
        path = next((a for a in cmd if a.endswith(".cpp")), "")
        text = fmt_pack.pack(cold_tables(text), dump, path)
        if os.environ.get("PA_OUTLINE"):
            write(os.path.join(os.environ["PA_OUTLINE"], os.path.basename(path) + ".s"), text)
        text = outline.share(text, AS_IS)
    if text != first:
        write(out, text)
    return 0


def wrap(cmd):
    if os.path.splitext(os.path.basename(cmd[0]))[0] == "cc1plus":
        return compile_twice(cmd)
    if os.path.splitext(os.path.basename(cmd[0]))[0].split("-")[-1] == "as":
        for p in (a for a in cmd[1:] if a.endswith(".s")):
            known = set(open(LIST).read().split()) if os.path.exists(LIST) else set()
            write(p, rewrite(read(p), known))
    return subprocess.run(cmd, **HIDE).returncode


def scan(elfs):
    home = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
    dump = os.path.join(home, "packages", "toolchain-riscv", "bin", "riscv-wch-elf-objdump" + (".exe" if os.name == "nt" else ""))
    names = set()
    for elf in elfs:
        n, flash, inside = collections.Counter(), False, ""
        for line in subprocess.run([dump, "-d", elf], capture_output=True, text=True, timeout=60, check=True, **HIDE).stdout.splitlines():
            m = re.match(r"([0-9a-f]+) <(.+)>:$", line)
            if m:
                flash, inside = int(m[1], 16) < 0x20000000, m[2]
            elif flash and (m := re.search(r"\t(?:jalr|jr)\t.*# ([0-9a-f]+) <([^>+]+)>$", line)) and int(m[1], 16) >= 0x20000000:
                n[m[2]] += 1
                if inside.startswith("__near_"):
                    n[m[2]] += 3
        names |= {f for f, c in n.items() if c >= 3 and not f.startswith("__riscv_") and "." not in f
                  and "_GLOBAL__N_" not in f and "3irq" not in f and "10irqDisable" not in f and "10irqRestore" not in f}
    with open(LIST, "w", newline="\n") as f:
        f.write("\n".join(sorted(names)) + "\n")
    print("near_calls: %d functions" % len(names))


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "scan":
        scan(sys.argv[2:])
    elif len(sys.argv) > 1:
        sys.exit(wrap([a for a in sys.argv[1:] if not a.startswith("=")]))
    else:
        sys.exit(__doc__)
