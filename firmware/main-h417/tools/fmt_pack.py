"""fmt_pack.py - printf texts of the V5F image in half the room. Called by tools/near_calls.py for every file.

A text with a conversion in it (%u, %s) goes to Fmt::vformat and nowhere else. Its most common pairs of bytes, and pairs
of those, each become one byte from 0x80 on. vformat unfolds them as it reads: one flash read for a pair, so a text takes no
more of them than before. The pairs are in src/system/FmtPairs.h, for both sides. Only string literals: an array keeps its size.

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
LITERAL = re.compile(r"^(\.LC\d+:\n)\t\.string\t\"((?:[^\"\\]|\\.)*)\"\n(?!\t\.(?:string|ascii))", re.M)


def pairs():
    return [(int(a, 16), int(b, 16)) for b, a in re.findall(r"0x([0-9A-F]{2})([0-9A-F]{2})u", open(PAIRS, encoding="utf-8").read())]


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


def pack(text):
    """An assembler file with its printf literals folded"""
    table = pairs()

    def one(m):
        s = bare(m[2])
        begin = text.rfind("\t.section\t", 0, m.start())
        if ".str1." not in text[begin:text.find("\n", begin)] or not s:
            return m[0]
        if max(s) > 127:
            sys.exit("fmt_pack: %r: Fmt::vformat would take a byte over 127 for a pair. ASCII only in the V5F image" % s)
        if not CONV.search(s):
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


def learn(build):
    old = pairs() if os.path.exists(PAIRS) else []
    every = {unfold(s, old) for o in glob.glob(os.path.join(build, "src", "**", "*.o"), recursive=True) for s in literals(o)}
    texts = [s for s in sorted(every) if CONV.search(s)]
    table, deep, now = [], {}, texts
    while len(table) < 128:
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
    table += [(0, 0)] * (128 - len(table))
    with open(PAIRS, "w", encoding="utf-8", newline="\n") as f:
        f.write("/* FmtPairs.h - written by tools/fmt_pack.py: what the bytes 0x80 to 0xFF of a folded printf text stand for, the first byte\n"
                " * in the low half. An old list costs bytes, never a wrong text. */\n#pragma once\n\n#include <stdint.h>\n\n#include \"pa_cold.h\"\n\n"
                "PA_COLD_DATA const uint16_t kFmtPairs[128] = {\n")
        for k in range(0, 128, 12):
            f.write("    " + " ".join("0x%02X%02Xu," % (b, a) for a, b in table[k:k + 12]) + "\n")
        f.write("};\n")
    print("fmt_pack: %d texts, %d B, folded %d B, deepest %d" % (len(texts), sum(map(len, texts)), sum(map(len, now)), max(deep.values())))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "pairs":
        learn(sys.argv[2])
    else:
        sys.exit(__doc__)
