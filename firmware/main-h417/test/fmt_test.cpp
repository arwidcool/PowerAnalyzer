// fmt_test.cpp - host test: system/Fmt gives exactly what C's snprintf gives for every form the firmware uses,
// including truncation and the returned length. Build: test/host_tests.bat.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "system/Fmt.h"

static int g_bad, g_n;

static void same(size_t n, const char *fmt, ...)
{
    char    a[128], b[128];
    va_list ap, aq;
    va_start(ap, fmt);
    va_copy(aq, ap);
    memset(a, 'Z', sizeof(a));
    memset(b, 'Z', sizeof(b));
    const int ra = Fmt::vformat(a, n, fmt, ap);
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
    }
    printf("%d checks, %d wrong\n%s\n", g_n, g_bad, g_bad ? "FMT FAIL" : "FMT PASS");
    return g_bad ? 1 : 0;
}
