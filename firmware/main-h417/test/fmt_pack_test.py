"""fmt_pack_test.py - only a text that reaches Fmt::vformat as its format, and nothing else, is folded (tools/fmt_pack.py). The real compiler, the
real wrapper, one source with every wrong use in it.  python test/fmt_pack_test.py"""
import os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import fmt_pack

GXX = os.path.join(os.environ.get("PLATFORMIO_CORE_DIR") or os.path.expanduser("~/.platformio"), "packages", "toolchain-riscv", "bin", "riscv-wch-elf-g++")
HEAD = '''#include <string.h>
#include "system/Fmt.h"
namespace Debug { void printf(const char *f, ...); void line(const char *tag, const char *f, ...); void print(const char *s); void row(const char *s, const char *t); }
void web(const char *s, unsigned n); extern char g[64]; extern const char *volatile g_last; struct Mail { const char *s; }; extern Mail g_mail;
'''
GOOD = '''void good(unsigned a, const char *s) {
    Debug::printf("  good one %lu, %s lost %lu\\r\\n", (unsigned long)a, s, (unsigned long)a);
    Debug::line("TAG %u x", "good two %lu, \\"quoted\\", (%s) lost\\r\\n", (unsigned long)a, s);
    Fmt::format(g, sizeof(g), "good three %lu, %s lost", (unsigned long)a, a > 3u ? "arg %u, yes lost" : "arg %u, no lost");
    Debug::printf(a == 1u ? "good first %lu, %lu lost" : a == 2u ? "good second %lu, %lu lost" : "good third %lu, %lu lost", 1ul, 2ul);
}
'''
BAD = '''const char *const kTable[] = {"bad table %lu, lost %lu", "bad second %lu, lost %lu"};
struct Row { const char *name; const char *help; }; extern const Row kRows[] = {{"x", "bad help %lu, lost %lu"}};
int bad(const char *s, unsigned k) {
    Debug::print("bad print %lu, lost %lu");
    web("bad web %lu, lost %lu", (unsigned)strlen(s));
    g_last = "bad stored %lu, lost %lu";
    g_mail.s = "bad mailbox %lu, lost %lu";
    Debug::row("bad fault %lu, lost %lu", kTable[k & 1u]);
    g[0] = "bad letter %lu, lost %lu"[k];
    Debug::print("bad both %lu, lost %lu"); Debug::printf("bad both %lu, lost %lu", 1ul, 2ul);
    const char *t = k > 4u ? "bad either %lu, lost %lu" : "bad or %lu, lost %lu"; Debug::print(t);
    return strcmp(s, "bad strcmp %lu, lost %lu");
}
'''
fails = 0


def check(ok, what):
    global fails
    fails += not ok
    print(("ok    " if ok else "FAIL  ") + what)


def build(source, tool="near_calls.py"):
    with tempfile.TemporaryDirectory() as d:
        src, obj = os.path.join(d, "x.cpp"), os.path.join(d, "x.o")
        open(src, "w").write(HEAD + source)
        r = subprocess.run([GXX, "-march=rv32imac_zba_zbb_zbc_zbs_xw", "-mabi=ilp32", "-Os", "-g", "-std=gnu++17", "-DCore_V5F", "-mno-save-restore", "-I", os.path.join(ROOT, "src"),
                            "-I", os.path.join(ROOT, "include"), "-wrapper", sys.executable.replace("\\", "/") + "," + os.path.join(ROOT, "tools", tool).replace("\\", "/"),
                            "-c", src, "-o", obj], capture_output=True, text=True, cwd=ROOT, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        return r, b"\0".join(fmt_pack.literals(obj)) + b"\0" if r.returncode == 0 else b""


table = fmt_pack.pairs()
check(0 < fmt_pack.sound(table) <= fmt_pack.DEEP, "the list of pairs: %d bytes waiting at most, room for %d" % (fmt_pack.sound(table), fmt_pack.DEEP))
worst = 0
for k in range(128):   # the same by running it: what waits while one code unfolds
    wait, c = [], 128 + k
    while table[k] != (0, 0):
        while c > 127:
            wait.append(table[c - 128][1])
            c = table[c - 128][0]
        worst = max(worst, len(wait))
        if not wait:
            break
        c = wait.pop()
check(worst == fmt_pack.sound(table), "counted while unfolding: %d" % worst)
r, t = build(GOOD + BAD)
check(r.returncode == 0, "compiles " + r.stderr[:400])
for s in re.findall(r'" *(good [^"\\]*)', GOOD):
    check(s.encode() not in t, "folded:     " + s)
check(b"TAG %u x\0" in t, "as written: the tag of a line")
for s in sorted(set(re.findall(r'"(bad [^"]*|arg [^"]*)"', GOOD + BAD))):
    check(s.encode() + b"\0" in t, "as written: " + s)
r, _ = build("void f(const char *s) { Debug::printf(s); }\n")
check(r.returncode != 0 and "no literal" in r.stderr, "a format that is no literal stops the build")
r, _ = build('void f(const char *s, int k) { Debug::printf(k ? "yes %u" : s, 1u); }\n')
check(r.returncode != 0 and "another source" in r.stderr, "nor may one side of a condition be something else")
r, _ = build("void f() { Debug::print(\"\\xC2\\xB5 A\"); }\n")
check(r.returncode != 0 and "ASCII" in r.stderr, "a literal with a byte over 127 stops the build")
for f in ("FwUpdate", "WebUpdate", "Http"):   # what goes to the page: reasons of the board lie folded in flash. "hold" of GET /api/fw was "Out??." once
    raw = [x.strip() for x in open(os.path.join(ROOT, "src", "net", f + ".cpp"), encoding="utf-8") if re.search(r"while \(\*\w+ |\*\w+\+\+ *[;)]|; \w+\+\+\) \{", x) and re.search(r"\*[a-z]\w*(\+\+)? *(!=|;|\))", x)]
    check(not raw, "net/%s.cpp reads every text with Fmt::Text %s" % (f, raw))
print("FMT_PACK " + ("FAIL: %d" % fails if fails else "PASS"))
sys.exit(fails != 0)
