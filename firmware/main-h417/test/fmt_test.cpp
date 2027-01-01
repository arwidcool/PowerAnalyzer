// fmt_test.cpp - host test: system/Fmt gives exactly what C's snprintf gives for every form the firmware uses,
// including truncation and the returned length. Built a second time with PA_FMT_FOLDED it reads the texts folded, as the V5F image
// has them (tools/fmt_pack.py), with the same answers asked for. Build: test/host_tests.bat.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "system/Fmt.h"

static int g_bad, g_n;

#if defined(PA_FMT_FOLDED)
#include "system/FmtPairs.h"
static size_t g_long, g_short;

/* the tool's fold(): every pair in the order of the list */
static const char *folded(const char *s)
{
    static char t[256];
    size_t      n = strlen(s);
    g_long += n;
    memcpy(t, s, n + 1u);
    for (unsigned k = 0u; k < 128u; k++) {
        size_t w = 0u;
        for (size_t r = 0u; r < n; r++) {
            const bool two = r + 1u < n && (unsigned char)t[r] == (kFmtPairs[k] & 0xFFu) && (unsigned char)t[r + 1u] == kFmtPairs[k] >> 8;
            t[w++] = two ? (char)(0x80u + k) : t[r];
            r += two;
        }
        t[n = w] = '\0';
    }
    g_short += n;
    return t;
}
#else
static const char *folded(const char *s) { return s; }
#endif

static void same(size_t n, const char *fmt, ...)
{
    char    a[128], b[128];
    va_list ap, aq;
    va_start(ap, fmt);
    va_copy(aq, ap);
    memset(a, 'Z', sizeof(a));
    memset(b, 'Z', sizeof(b));
    const int ra = Fmt::vformat(a, n, folded(fmt), ap);
    const int rb = vsnprintf(b, n, fmt, aq);
    va_end(aq);
    va_end(ap);
    g_n++;
    if (ra != rb || memcmp(a, b, sizeof(a)) != 0) {
        g_bad++;
        printf("  MISMATCH \"%s\" n=%u: \"%.60s\" (%d) vs \"%.60s\" (%d)\n", fmt, (unsigned)n, a, ra, b, rb);
    }
}

int main()
{
    const unsigned long ul[] = {0ul, 1ul, 9ul, 10ul, 123ul, 65535ul, 4294967295ul};
    const int           si[] = {0, 1, -1, 42, -42, 32767, -32768, 2147483647, -2147483647 - 1};
    for (size_t n : {size_t(128), size_t(8), size_t(1), size_t(0)}) {
        for (unsigned long v : ul) {
            same(n, "%lu|%8lu|%2lu|%10lu|%03lu|%06lu|%08lX|%0*lu|%lx", v, v, v, v, v, v, v, 3, v, v);
            same(n, "%u|%2u|%5u|% 6u|%03u|%04X|%02X|%x|%.3u|%-6u|", (unsigned)v, (unsigned)v, (unsigned)v,
                 (unsigned)v, (unsigned)v, (unsigned)(v & 0xFFFF), (unsigned)(v & 0xFF), (unsigned)v, (unsigned)v,
                 (unsigned)v);
            same(n, "%zu", (size_t)v);
        }
        for (int v : si) {
            same(n, "%d|%i|%5d|%-5d|%05d|%+d|% d|%ld|%hi", v, v, v, v, v, v, v, (long)v, v);
        }
        for (const char *s : {"", "a", "PASS", "a long string past widths"}) {
            same(n, "[%s][%-5s][%10s][%-17s][%7s][%.2s][%c]%%", s, s, s, s, s, s, s[0] ? s[0] : '-');
        }
        same(n, "[%-5s] %-17s%-4s%10s", "boot", "clock", "PASS", "--");
        same(n, "%s%lu.%0*lu", "-", 12ul, 3, 45ul);
        same(n, "  name %s, %lu steps, [%-12s] %c", "Gr\xC3\xB6\xC3\x9F" "e \xE2\x82\xAC \x80\xFF", 7ul, "\xC2\xB5" "A", 0xB0);   /* a name of the user: bytes over 127 pass as they are */
        same(n, "  steps %lu  falls %lu, %lu reads, resets %lu%s %-4s%%\r\n", 1ul, 22ul, 333ul, 4444ul, "ok", "x");
    }
#if defined(PA_FMT_FOLDED)
    printf("texts %u B, folded %u B\n", (unsigned)g_long, (unsigned)g_short);
    g_bad += g_short * 10u > g_long * 9u;   /* else next to nothing was folded and tested */
#endif
    printf("%d checks, %d wrong\n%s\n", g_n, g_bad, g_bad ? "FMT FAIL" : "FMT PASS");
    return g_bad ? 1 : 0;
}
