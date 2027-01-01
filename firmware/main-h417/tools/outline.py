"""outline.py - a run of instructions that cold code has again and again stands in flash once (V5F). Called by tools/near_calls.py.

Three kinds of a run, all of whole instructions between two branch targets, and what stands in its place:
  call    it ends with a call of f: `call run`, and the run ends with a jump to f. f returns to where the run was called
  tail    it ends with the function's own end: a jump to the run
  link    any other: `jal t0, run`, and the run ends with `jr t0` in its 4 byte form (include/v5f_jump.h). Only in functions that use t0 for
          nothing but their register saves
The instructions are the compiler's, in its order, with the same registers and the same stack. What changes is that ra (call) or
t0 (link) holds another address while the run goes, so no run of that kind has the register in it. Only functions in .text.cold, never
those an interrupt or code with interrupts off reaches (near_calls.AS_IS): a run costs two jumps.

Runs without a name of their own file are shared by all files, one copy by the linker. tools/outline.txt lists those that are worth it: a
list out of date costs bytes, nothing else. The others count within their file.

  PA_OUTLINE=<folder> pio run ...                 every compiled file leaves its text there
  python tools/outline.py learn <folder>          writes tools/outline.txt
Every compile puts the runs back where they were and compares with what the compiler wrote (back()). The finished image:
  python tools/outline.py check <firmware.elf>    the registers, and how each run is entered and left. tools/build.sh runs it
"""
import collections
import glob
import hashlib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(HERE, "outline.txt")
NEAR = os.path.join(os.path.dirname(HERE), "ldscripts", "near_v5f.ld")
HOME = "\tjalr\tzero,0(t0)"   # 4 bytes, under .option norvc: an interrupt at a 2 byte jump through a register stopped the V5F
MOST = 14    # instructions in a run
WORTH = 6    # bytes, a guess of what the assembler makes of it: under this it is not worth the jumps
COLD = re.compile(r"\.text\.cold\b")
SECTION = re.compile(r"\s*\.(?:section\s+([^\s,]+)|(text|data|bss)\b)")
NAME = re.compile(r"[A-Za-z_.$][\w.$]*")
PLAIN = re.compile(r"(lui|li|mv|not|neg|add|addi|sub|and|andi|or|ori|xor|xori|andn|orn|xnor|sll|slli|srl|srli|sra|srai|slt|slti|sltu|sltiu|seqz|snez|sltz|sgtz|"
                   r"mul|mulh|mulhu|mulhsu|lw|lh|lhu|lb|lbu|sw|sh|sb|sh[123]add|zext\.[bh]|sext\.[bh]|min|max|minu|maxu|ro[lr]|rori|rev8|orc\.b|clz|ctz|cpop|"
                   r"b(?:set|clr|inv|ext)i?)\t")
NOTE = re.compile(r"\t\.(loc|cfi_\w+|file)\b|\.L(small_)?(V[LU]|B[BE])\w*:")   # the debugger's, between the instructions


def near_names():
    return set(re.findall(r"\.s?(?:bss|data)\.([\w.$]+)\)", open(NEAR, encoding="utf-8").read())) if os.path.exists(NEAR) else set()


def size(ins, near):
    """Bytes of an instruction, about: what has a 2 byte form, and what the linker takes out next to gp"""
    op, _, arg = ins.partition("\t")
    if (m := re.search(r"%(hi|lo)\(([\w.$]+)", arg)):
        return 0 if m[1] == "hi" and m[2] in near else 4
    a = re.split(r"[,()]", arg)
    low = lambda *r: all(re.fullmatch(r"s[01]|a[0-5]", x) for x in r)
    num = lambda x, lo, hi: re.fullmatch(r"-?\d+", x) is not None and lo <= int(x) <= hi
    if op in ("mv", "ret", "call", "tail"):
        return 2 if op in ("mv", "ret") else 4
    if op == "li" and num(a[1], -32, 31) or op == "addi" and a[0] == a[1] and (num(a[2], -32, 31) or a[0] == "sp" and num(a[2], -512, 496)):
        return 2
    if op in ("lw", "sw") and (a[2] == "sp" and num(a[1] or "0", 0, 252) or low(a[0], a[2]) and num(a[1] or "0", 0, 124)):
        return 2
    if op in ("lbu", "sb") and low(a[0], a[2]) and num(a[1] or "0", 0, 31) or op in ("lhu", "sh") and low(a[0], a[2]) and num(a[1] or "0", 0, 62):
        return 2
    if op == "add" and a[0] in a[1:] or op in ("and", "or", "xor", "sub") and a[0] == a[1] and low(a[0], a[2]) or op == "slli" and a[0] == a[1]:
        return 2
    return 2 if op in ("srli", "srai", "andi") and a[0] == a[1] and low(a[0]) and (op != "andi" or num(a[2], -32, 31)) else 4


def functions(lines, as_is):
    """Every cold function that may be touched: its stretches of plain instructions as [(line, instruction)], a stretch ending at a branch, a
    branch target, or with a call or the end of the function in it. And whether t0 is free in it"""
    goal, sec = set(), ".text"
    for line in lines:
        if (m := SECTION.match(line)):
            sec = m[1] or "." + m[2]
        elif line[:1] == "\t" and not sec.startswith(".debug") and ".L" in line and not line.startswith(("\t.loc", "\t.size", "\t.set", "\t.type")):
            goal |= set(re.findall(r"\.L[\w$]+", line))
    sec, me, out, cur, bare, parts = ".text", None, [], [], True, []
    for n, line in enumerate(lines):
        if (m := SECTION.match(line)):
            sec = m[1] or "." + m[2]
        elif (m := re.match(r"\t\.type\t(\S+), @function$", line)):
            me, cur, parts, bare = m[1] if COLD.match(sec) and not as_is.search(m[1]) else None, [], [], True
        elif me and line.startswith("\t.size\t" + me + ","):
            out.append(([p for p in parts + [cur] if p], bare))
            me = None
        elif me and (m := re.match(r"(\S+):", line)):
            if m[1] in goal:
                parts.append(cur)
                cur = []
        elif me and line[:1] == "\t" and line[1:2] != ".":
            ins = line[1:].rstrip()
            bare = bare and (not re.search(r"\bt0\b", ins) or ins.startswith("call\tt0,__"))
            if PLAIN.match(ins):
                cur.append((n, ins))
                continue
            if re.match(r"(call|tail)\t[\w.$]+$|ret$", ins):
                cur.append((n, ins))
            parts.append(cur)
            cur = []
        elif me and line[:1] == "\t" and re.match(r"\t\.(option|insn|word|align|macro)", line):
            parts.append(cur)
            cur = []
    return out


def kind(seq, bare):
    last, body = seq[-1].partition("\t")[0], "\n".join(seq[:-1])
    if last == "call":
        return "call" if not re.search(r"\bra\b", body) else None
    if last in ("tail", "ret"):
        return "tail"
    return "link" if bare and not re.search(r"\bt0\b", "\n".join(seq)) else None


def gain(bytes_, n, k):
    return n * bytes_ - n * 4 - bytes_ - (4 if k == "link" else 0) - (2 if k == "tail" else 0)   # tail: a short jump is often enough, but not sure


def choose(parts, near, rounds, allow, least):
    """Runs worth it, the best first: [(instructions, kind, places)]. Places: (stretch, from, to). The stretches get holes where they were"""
    done = []
    for _ in range(rounds):
        seen = collections.defaultdict(list)
        for p, (s, bare) in enumerate(parts):
            for i in range(len(s)):
                if s[i] is None:
                    continue
                for j in range(i + 1, min(len(s), i + MOST)):
                    if s[j] is None:
                        break
                    seen[tuple(x[1] for x in s[i:j + 1])].append((p, i, j))
        worth = []
        for seq, at in seen.items():
            if len(at) < 2 or not allow(seq):
                continue
            b = sum(size(x, near) for x in seq)
            if gain(b, len(at), "call") >= least:
                worth.append((gain(b, len(at), "call"), b, seq, at))
        before = len(done)
        for _, b, seq, at in sorted(worth, key=lambda w: (-w[0], w[2])):
            good, end = [], (-1, -1)
            for p, i, j in at:
                s, bare = parts[p]
                if (p, i) > end and all(x is not None for x in s[i:j + 1]) and kind(seq, bare):
                    good.append((p, i, j))
                    end = (p, j)
            if len(good) < 2 or gain(b, len(good), kind(seq, True)) < least:
                continue
            done.append((seq, kind(seq, True), [[x[0] for x in parts[p][0][i:j + 1]] for p, i, j in good]))
            for p, i, j in good:
                parts[p][0][i:j + 1] = [None] * (j + 1 - i)
        if len(done) == before:
            break
    return done


def own_names(text):
    """Names that mean something in this file only"""
    public = set(re.findall(r"^\t\.(?:globl|global|weak)\t(\S+)", text, re.M))
    return {n for n in re.findall(r"^([A-Za-z_.$][\w.$]*):", text, re.M)} | set(re.findall(r"^\t\.(?:set|local|comm)\t([\w.$]+)", text, re.M)) - public, public


def alien(seq, own, public):
    """No name of this file in it: the same text is the same code in every file"""
    for x in seq:
        for n in re.findall(r"%(?:hi|lo)\(([\w.$]+)", x) + re.findall(r"^(?:call|tail)\t([\w.$]+)", x):
            if n.startswith(".L") or n in own and n not in public:
                return False
    return True


def share(text, as_is, known=None):
    lines = text.split("\n")
    near, (own, public) = near_names(), own_names(text)
    parts = [(s, bare) for f, bare in functions(lines, as_is) for s in f]
    known = known if known is not None else [tuple(l.split("; ")) for l in open(LIST, encoding="utf-8").read().replace(" | ", "\t").split("\n") if l] if os.path.exists(LIST) else []
    runs = []
    first = collections.defaultdict(list)
    for p, (s, bare) in enumerate(parts):
        for i, x in enumerate(s):
            first[x[1]].append((p, i))
    for seq in known:
        if seq[0] not in first or not alien(seq, own, public):
            continue
        at = []
        for p, i in first[seq[0]]:
            s, bare = parts[p]
            if i + len(seq) <= len(s) and all(s[i + k] is not None and s[i + k][1] == x for k, x in enumerate(seq)) and kind(seq, bare):
                at.append([x[0] for x in s[i:i + len(seq)]])
                s[i:i + len(seq)] = [None] * len(seq)
        if at:
            runs.append((seq, kind(seq, True), at, True))
    runs += [(seq, k, at, False) for seq, k, at in choose(parts, near, 4, lambda seq: True, WORTH)]
    for seq, k, at, everywhere in runs:
        name = "__out_%s%s" % ("" if everywhere else "L_", hashlib.sha1("\n".join(seq).encode()).hexdigest()[:12])
        for where in at:
            for n in where:
                lines[n] = ""
            lines[where[-1]] = {"call": "\tcall\t", "tail": "\ttail\t", "link": "\tjal\tt0,"}[k] + name
        if everywhere:
            lines += ["\t.section\t.text.cold.near.%s,\"axG\",@progbits,%s,comdat" % (name, name), "\t.weak\t" + name, "\t.hidden\t" + name]
        else:
            lines.append("\t.section\t.text.cold.near.%s,\"ax\",@progbits" % name)
        end = {"call": "\ttail\t" + seq[-1].split("\t")[-1], "tail": "\t" + seq[-1], "link": "\t%s\n\t.option\tpush\n\t.option\tnorvc\n%s\n\t.option\tpop" % (seq[-1], HOME)}[k]
        lines += ["\t.align\t1", "\t.type\t%s, @function" % name, name + ":"] + ["\t" + x for x in seq[:-1]] + [end, "\t.size\t%s, .-%s" % (name, name)]
    out = "\n".join(lines) + "\n"
    if back(out) != [x for x in text.split("\n") if x and not NOTE.match(x)]:
        sys.exit("outline: put back in its places, the code is not what the compiler wrote")
    return out


def back(text):
    """The lines with every run in its places again"""
    runs, lines, at = {}, [], None
    for line in text.split("\n"):
        if re.match(r"\t\.section\t\.text\.cold\.near\.__out_", line):
            at = []
        elif at is None:
            lines.append(line)
        elif (m := re.match(r"\t\.size\t(__out_\w+),", line)):
            runs[m[1]], at = at, None
        elif not line.startswith("\t.") and not line.endswith(":"):
            at.append(line)
    out = []
    for line in lines:
        m = re.match(r"\t(call\t|tail\t|jal\tt0,)(__out_\w+)$", line)
        if not m:
            out += [line] if line and not NOTE.match(line) else []
            continue
        body = list(runs[m[2]])
        if m[1] == "call\t":
            assert body[-1].startswith("\ttail\t")
            body[-1] = "\tcall\t" + body[-1][6:]
        elif m[1] != "tail\t":
            assert body.pop() == HOME
        out += body
    return out


def check(elf):
    """Read from the image: a run entered by t0 has no t0 in it but its return, and the function it is in uses t0 for nothing else. One entered by
    a call has no ra in it and ends in a jump. None holds a branch"""
    import near_calls
    home = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
    dump = os.path.join(home, "packages", "toolchain-riscv", "bin", "riscv-wch-elf-objdump" + (".exe" if os.name == "nt" else ""))
    import subprocess
    code, last, me = {}, {}, ""   # by address: two files can have a run of one name
    for line in subprocess.run([dump, "-d", elf], capture_output=True, text=True, timeout=60, check=True, **near_calls.HIDE).stdout.split("\n"):
        if (m := re.match(r"([0-9a-f]+) <(.+)>:$", line)):
            me = int(m[1], 16)
            code[me] = (m[2], [])
        elif (m := re.match(r"\s*[0-9a-f]+:\t([0-9a-f ]+?)\s*\t(\S+)\t?(.*)", line)):
            code[me][1].append((m[2], m[3]))
            last[me] = len(m[1].replace(" ", "")) // 2
    bad, places = [], 0
    reg = lambda r, x: re.search(r"\b%s\b" % r, x[1].split("#")[0].split("<")[0])
    for f, body in code.values():
        for op, arg in body:
            m = re.search(r"\b([0-9a-f]+) <(__out_\w+)>", arg)
            if not m:
                continue
            places += 1
            run, name = code[int(m[1], 16)][1], m[2]
            far = run[-1][0] == "jr" and run[-1][1].endswith(")") or "(t1)" in run[-1][1]   # auipc t1 before it: a jump too far for one
            inner = [x for x in run[:-1] if re.match(r"(beq|bne|blt|bge)\w*$|(j|jal|jalr|jr|ret|ecall|csr\w+)$", x[0])]
            if inner:
                bad.append("%s: a branch in %s" % (f, name))
            if op == "jal" and arg.startswith("t0"):
                if last[int(m[1], 16)] != 4:
                    bad.append("%s ends with a 2 byte jump: an interrupt at it may stop the V5F" % name)
                if run[-1] != ("jr", "t0") or any(reg("t0", x) for x in run[:-1]) or any(reg("t0", x) and x[0] != "jal" for x in body):
                    bad.append("%s: t0 is not free for %s" % (f, name))
            elif op != "j" and (any(reg("ra", x) for x in run[:-1]) or run[-1][0] != "j" and not far):
                bad.append("%s: ra is not free for %s" % (f, name))
            if near_calls.AS_IS.search(f):
                bad.append("%s is reached by an interrupt" % f)
    for b in bad[:20]:
        print("outline: " + b)
    print("outline: %d runs in %d places looked at, %d wrong" % (sum(f.startswith("__out_") for f, _ in code.values()), places, len(bad)))
    return bool(bad) or not places


def learn(folder):
    import near_calls
    near, parts = near_names(), []
    for p in sorted(glob.glob(os.path.join(folder, "*.s"))):
        text = open(p, encoding="utf-8", errors="surrogateescape").read()
        own, public = own_names(text)
        for f, bare in functions(text.split("\n"), near_calls.AS_IS):
            for s in f:
                parts.append(([x if alien((x[1],), own, public) else None for x in s], bare))
    best = choose(parts, near, 5, lambda seq: True, WORTH)
    with open(LIST, "w", encoding="utf-8", newline="\n") as f:
        f.write("".join("; ".join(seq).replace("\t", " | ") + "\n" for seq, _, _ in best))
    print("outline: %d runs, %d places, about %d B" % (len(best), sum(len(a) for _, _, a in best),
                                                     sum(gain(sum(size(x, near) for x in s), len(a), k) for s, k, a in best)))


if __name__ == "__main__":
    sys.path.insert(0, HERE)
    if len(sys.argv) == 3 and sys.argv[1] == "learn":
        learn(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "check":
        sys.exit(check(sys.argv[2]))
    else:
        sys.exit(__doc__)
