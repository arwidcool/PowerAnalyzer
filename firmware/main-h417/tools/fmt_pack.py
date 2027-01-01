"""fmt_pack.py - printf texts of the V5F image in half the room. Called by tools/near_calls.py for every file.

The most common pairs of bytes of a text, and pairs of those, each become one byte from 0x80 on. Fmt::vformat unfolds them as it
reads: a folded text takes half the flash reads, and the pairs lie in code RAM. The pairs are in src/system/FmtPairs.h, for both sides.

For anything but vformat a folded text is garbage. So a literal is folded only when the compiler's own list of statements
(-fdump-tree-gimple) has it as the format of Debug::printf, Debug::line or Fmt::format, nowhere else, and no table points to it. Any
other use and it stays as written. The build stops when a format is no literal: a text with bytes over 127 would be taken for a
folded one. test/fmt_pack_test.py has every wrong use in it.

Texts without a conversion that are only printed are folded with the same pairs: by Debug::print, as a %s, the reasons the board's files
give (ScpiDev's errors, the note on the front panel). What prints them reads them with Fmt::Text, which unfolds what lies in flash.
printed() finds them in the source; one that the list of statements has in a call of any other function stays as written. The table
of commands in net/Scpi.cpp folds itself, with pairs of its own.

  python tools/fmt_pack.py check <firmware.elf>         every folded text in the image unfolds whole. tools/build.sh runs it
  python tools/fmt_pack.py pairs <build dir>/main_v5f   writes src/system/FmtPairs.h anew. Stale: costs bytes, nothing else
"""
import collections
import glob
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PAIRS = os.path.join(ROOT, "src", "system", "FmtPairs.h")
DEEP = 12   # pairs inside pairs at most: Fmt.cpp keeps that many bytes waiting
CONV = re.compile(rb"%[-0+]?\d*(?:\.(?:\d+|\*))?\*?\d*l?[udxXsc]")
ESC = {"n": 10, "r": 13, "t": 9, "b": 8, "f": 12, "v": 11, "a": 7}
FORMAT = {"Debug::printf": 0, "Debug::line": 1, "Fmt::format": 2}   # which argument is the format
TABLES = {"cmdKnob"}   # takes its format from a const table of ASCII texts (board/Cal.cpp): those stay as written
TEXT = re.compile(r'"(?:[^"\\\n]|\\.)*"')
LITERAL = re.compile(r"^(\.LC\d+:\n)\t\.string\t\"((?:[^\"\\]|\\.)*)\"\n(?!\t\.(?:string|ascii))", re.M)


def pairs():
    return [(int(a, 16), int(b, 16)) for b, a in re.findall(r"0x([0-9A-F]{2})([0-9A-F]{2})u", open(PAIRS, encoding="utf-8").read().split("kScpiPairs[")[0])]


def fold(s, table):
    for k, (a, b) in enumerate(table):
        s = s.replace(bytes((a, b)), bytes((128 + k,)))
    return s


def unfold(s, table):
    out, wait = bytearray(), list(reversed(s))
    while wait:
        c = wait.pop()
        if c < 128:
            out.append(c)
        else:
            wait += [table[c - 128][1], table[c - 128][0]]
    return bytes(out)


def bare(text):
    """The bytes of an assembler string"""
    return re.sub(rb"\\([0-7]{1,3}|.)", lambda m: bytes((int(m[1], 8) if m[1][:1].isdigit() else ESC.get(m[1].decode(), m[1][0]),)),
                  text.encode("utf-8", "surrogateescape"))


def argument(line, call):
    """Where the format of this call begins"""
    hidden = TEXT.sub(lambda m: "x" * len(m[0]), line)   # no comma or bracket of a text counts
    at, deep, left = call.start(2), 0, FORMAT[call[1]]
    while left:
        deep += (hidden[at] in "([{<") - (hidden[at] in ")]}>")
        left -= hidden[at] == "," and deep == 0
        at += 1
    return at + (line[at] == " ")


def uses(dump):
    """The literals that are a format, and all that are anything else, out of the compiler's list of statements"""
    fmt, other = set(), set()
    for body in re.split(r"^(?=[^\s{}].*\(.*\)$)", dump, flags=re.M):
        me = re.split(r"\s\(", body.split("\n")[0])[0].split("::")[-1].split(" ")[-1]
        lines, either, at = body.split("\n")[1:], [], {}
        for n, line in enumerate(lines):
            call = re.match(r"\s*(?:[\w.]+ = )?([\w:]+) \((.*)\);", line)
            if call and call[1] in FORMAT:
                at[n] = argument(line, call)
                name = re.match(r"iftmp\.\d+", line[at[n]:])   # "a %u" or "b %u", by a condition
                if name:
                    either.append(name[0])
                elif line[at[n]] != '"' and me not in TABLES:
                    sys.exit("fmt_pack: %s: the format is no literal. Pass the text as an argument of \"%%s\"\n  %s" % (me, line.strip()))
            elif call and call[1] == "Fmt::vformat" and me not in ("emit", "format"):
                sys.exit("fmt_pack: %s calls Fmt::vformat itself: use Fmt::format or Debug::printf" % me)
        for name in either:   # grows: one condition in another
            for n, line in enumerate(lines):
                if not re.search(re.escape(name) + r"\b", line) or re.match(r"\s*const char \* " + re.escape(name) + ";", line):
                    continue
                m = re.match(r"\s*" + re.escape(name) + r" = (?:(iftmp\.\d+);$|(?=\"))", line)
                if m and m[1]:
                    either += [m[1]] if m[1] not in either else []
                elif m:
                    at[n] = m.end()
                elif not (n in at and line[at[n]:].startswith(name)) and not any(re.match(r"\s*%s = %s;" % (re.escape(e), re.escape(name)), line) for e in either):
                    sys.exit("fmt_pack: %s: a format by a condition has another source or use\n  %s" % (me, line.strip()))
        for n, line in enumerate(lines):
            for m in TEXT.finditer(line):
                (fmt if at.get(n) == m.start() else other).add(bare(m[0][1:-1]))
    return fmt, other


def sound(table):
    """A code stands for two bytes, or for codes before it: unfolding ends, never inside a pair, with at most DEEP waiting"""
    deep = {}
    for k, (a, b) in enumerate(table):
        if (a, b) == (0, 0):
            continue   # not used
        if 0 in (a, b) or max(a, b) >= 128 + k or any(x > 127 and table[x - 128] == (0, 0) for x in (a, b)):
            return 0
        deep[128 + k] = max(1 + deep.get(a, 0), deep.get(b, 0) if b > 127 else 1)
    return max(deep.values()) if max(deep.values()) <= DEEP else 0


# Files whose texts go out as they are: network names
OTHERS = {"board/Eth.cpp"}
PRINTS = {"Debug::printf", "Debug::print", "Debug::line", "Debug::writeLine", "Fmt::format", "Scpi::error", "result", "note", "sweepStop"}
# ... and in these files, where put() and Out::s() read them with Fmt::Text, as what a function returns
NET = {"net/FwUpdate.cpp": {"FAIL", "fail", "put"}, "net/WebUpdate.cpp": {"FAIL", "NOPE", "bad", "put"}, "net/Http.cpp": {"o.s", "answer"}, "net/Scpi.cpp": {"put", "more"}, "v5f/App.cpp": {"lap"}}
TOLD = re.compile(r'"((?:[^"\\\n]|\\.)*)"')


def printed(path):
    """The literals of a source file that are only printed"""
    m = re.search(r"src[/\\]((?:board|v5f|net|system)[/\\]\w+\.cpp)$", path)
    if not m or not os.path.exists(path):
        return set()
    name = m[1].replace("\\", "/")
    reasons = name.startswith("board/") and name not in OTHERS or name == "net/ScpiCal.cpp"
    src = open(path, encoding="utf-8").read()
    src = re.sub(r'"(?:[^"\\\n]|\\.)*"|/\*.*?\*/|//[^\n]*', lambda k: k[0] if k[0][0] == '"' else " " * len(k[0]), src, flags=re.S)
    yes, no = set(), set()
    for m in TOLD.finditer(src):
        s = bare(re.sub(r"\\x([0-9a-fA-F]{2})", lambda k: "\\%03o" % int(k[1], 16), m[1]))
        i, deep, call = m.start() - 1, 0, ""
        first = src[:m.start()].rstrip()[-1:] == "{"   # a name in a table: compared
        while i > 0:
            c = src[i]
            if c == '"':
                i -= 1
                while src[i] != '"' or src[i - 1] == "\\":
                    i -= 1
            elif c in ")]}":
                deep += 1
            elif c in "([{":
                if deep == 0:
                    call = re.search(r"([\w:.]*)\s*$", src[max(0, i - 60):i])[1] if c == "(" else c
                    break
                deep -= 1
            elif c == ";" and deep == 0:
                call = ";"
                break
            i -= 1
        ok = not first and (call in PRINTS or name in NET and (call in NET[name] or re.search(r"\{-\d+, $" if name == "net/Scpi.cpp" else r"return\s*$", src[max(0, m.start() - 20):m.start()])) or reasons and call not in {"strcmp", "strncmp", "memcmp", "strcpy", "strlen", "memcpy", "opt", "is", "word", "choice", "choiceName"})
        (yes if ok else no).add(s)
    return {s for s in yes - no if len(s) > 5 and max(s) < 128 and not CONV.search(s)}


# What may take such a text: each of these only prints it, or keeps it for one that does
TAKES = PRINTS | {"error", "print", "writeLine", "drop", "end", "azEnd", "finish", "abortWith", "trip", "down", "slipped", "supplyTrip", "startRelease",
                  "tstEnd", "toOff", "toFixed", "printUv", "lap", "fail", "bad", "put", "more", "answer", "s", "lapDone", "said"}


def taken(dump, s):
    """False: a function that is not one of these gets the text"""
    for line in dump.split("\n"):
        if '"' in line and any(bare(m[0][1:-1]) == s for m in TEXT.finditer(line)):
            call = re.match(r"\s*(?:[\w.*<>\[\]: ->]+ = )?([\w:{}<>.]+) \((.*)\);", TEXT.sub('"', line))
            if call and call[1] not in TAKES and call[1].split("::")[-1] not in TAKES:
                return False
    return True


def pack(text, dump, path=""):
    """An assembler file with its printf literals folded"""
    table = pairs()
    if not sound(table):
        sys.exit("fmt_pack: FmtPairs.h is no list of pairs")
    fmt, other = uses(dump)
    plain = {s for s in printed(path) if taken(dump, s)}
    tables, debug = set(), False   # an address of a text in data, not the debugger's
    for line in text.split("\n"):
        if line.startswith(("\t.section\t", "\t.text", "\t.data", "\t.bss")):
            debug = line.startswith("\t.section\t.debug")
        elif not debug and (m := re.match(r"\t\.(?:word|4byte|long|dword)\t.*?(\.LC\d+)", line)):
            tables.add(m[1])

    def one(m):
        s = bare(m[2])
        begin = text.rfind("\t.section\t", 0, m.start())
        if ".str1." not in text[begin:text.find("\n", begin)] or not s:
            return m[0]
        if max(s) > 127:
            sys.exit("fmt_pack: %r: Fmt::vformat would take a byte over 127 for a pair. ASCII only in the V5F image" % s)
        if s not in plain and (not CONV.search(s) or s not in fmt or s in other or m[1].split(":")[0] in tables):
            return m[0]
        f = fold(s, table)
        assert unfold(f, table) == s, s
        return '%s\t.string\t"%s"\n' % (m[1], "".join("\\%03o" % c if c < 32 or c > 126 or c in b'"\\' else chr(c) for c in f))
    return LITERAL.sub(one, text)


def literals(path):
    """Every text in the string sections of an object file"""
    d = open(path, "rb").read()
    at, = struct.unpack_from("<I", d, 32)
    size, n, names = struct.unpack_from("<HHH", d, 46)
    head = [struct.unpack_from("<10I", d, at + k * size) for k in range(n)]
    for h in head:
        name = d[head[names][4] + h[0]:]
        if b".str1." in name[:name.index(0)]:
            yield from d[h[4]:h[4] + h[5]].split(b"\0")


def table_of(texts, most):
    table, deep, now = [], {}, texts
    while len(table) < most:
        seen = collections.Counter()
        for s in now:
            last = None
            for p in zip(s, s[1:]):
                seen[p] += p != last or p[0] != p[1]   # "   " is one pair of blanks, not two
                last = None if p == last else p
        best = next(((p, c) for p, c in seen.most_common() if max(deep.get(p[0], 0), deep.get(p[1], 0)) < DEEP - 1), None)
        if best is None or best[1] < 4:
            break
        code = 128 + len(table)
        deep[code] = 1 + max(deep.get(x, 0) for x in best[0])
        table.append(best[0])
        now = [s.replace(bytes(best[0]), bytes((code,))) for s in now]
    print("fmt_pack: %d texts, %d B, folded %d B, deepest %d" % (len(texts), sum(map(len, texts)), sum(map(len, now)), max(deep.values())))
    return table + [(0, 0)] * (most - len(table))


def learn(build):
    old   = pairs() if os.path.exists(PAIRS) else []
    every = {unfold(s, old) for o in glob.glob(os.path.join(build, "src", "**", "*.o"), recursive=True) for s in literals(o)}
    base  = os.path.join(build, "src")
    told  = set()
    for o in glob.glob(os.path.join(base, "**", "*.o"), recursive=True):
        told |= printed(os.path.join(ROOT, "src", os.path.relpath(o, base)[:-2] + ".cpp"))
    scpi  = open(os.path.join(ROOT, "src", "net", "Scpi.cpp"), encoding="utf-8").read()
    with open(PAIRS, "w", encoding="utf-8", newline="\n") as f:
        f.write("/* FmtPairs.h - written by tools/fmt_pack.py: what the bytes 0x80 to 0xFF of a folded printf text stand for, the first byte\n"
                " * in the low half. An old list costs bytes, never a wrong text. kScpiPairs: the same for the table of commands in net/Scpi.cpp */\n"
                "#pragma once\n\n#include <stdint.h>\n\n#include \"pa_cold.h\"\n")
        for name, texts, most in (("kFmtPairs", [s for s in sorted(every) if CONV.search(s) or s in told], 128),
                                  ("kScpiPairs", [s.encode() for s in re.findall(r'^    \{"([^"]+)", (?:c|par)', scpi, re.M)], 64)):
            table = table_of(texts, most)
            f.write("\n" + ("PA_COLD_DATA " if most < 128 else "#if defined(__riscv)\n__attribute__((section(\".itcm.const\")))   /* read at every character: from flash a long answer took 50 us more */\n"
                            "#endif\n") + "constexpr uint16_t %s[%d] = {\n" % (name, most))
            for k in range(0, most, 12):
                f.write("    " + " ".join("0x%02X%02Xu," % (b, a) for a, b in table[k:k + 12]) + "\n")
            f.write("};\n")


def check(elf):
    d, table = open(elf, "rb").read(), pairs()
    at, = struct.unpack_from("<I", d, 32)
    size, n, names = struct.unpack_from("<HHH", d, 46)
    head = [struct.unpack_from("<10I", d, at + k * size) for k in range(n)]
    sec = {d[head[names][4] + h[0]:].split(b"\0", 1)[0]: h for h in head}
    sym, txt = sec[b".symtab"], sec[b".strtab"]
    addr = next(struct.unpack_from("<I", d, k + 4)[0] for k in range(sym[4], sym[4] + sym[5], 16)
                if d[txt[4] + struct.unpack_from("<I", d, k)[0]:].startswith(b"_ZL9kFmtPairs\0"))
    code = sec[b".highcode"]
    there = struct.unpack_from("<128H", d, code[4] + addr - code[3])
    if [(x & 255, x >> 8) for x in there] != table or not sound(table):
        sys.exit("fmt_pack: the image unfolds with other pairs than FmtPairs.h")
    print("fmt_pack: pairs of the image right, at most %d bytes waiting of %d" % (sound(table), DEEP))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "check":
        sys.exit(check(sys.argv[2]))
    if len(sys.argv) == 3 and sys.argv[1] == "pairs":
        learn(sys.argv[2])
    else:
        sys.exit(__doc__)
