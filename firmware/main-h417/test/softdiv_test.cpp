/* softdiv_test.cpp - SoftDiv.h against the PC's own division and strtoul/strtol. */
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../src/system/SoftDiv.h"

static uint64_t s = 88172645463325252ull;
static uint64_t rnd() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }

int main()
{
    long bad = 0;
    const uint64_t e[] = {1u, 2u, 3u, 9u, 10u, 199u, 200u, 0x7FFFFFFFu, 0x80000000u, 0x80000001u, 0xFFFFFFFFu, 0x100000000ull,
                          0x7FFFFFFFFFFFFFFFull, 0x8000000000000000ull, 0xFFFFFFFFFFFFFFFFull, 0u};
    const int ne = (int)(sizeof e / sizeof e[0]);
    const auto one = [&](uint64_t n, uint64_t d) {
        uint64_t r;
        if (d != 0u && (SoftDiv::divMod64(n, d, r) != n / d || r != n % d)) bad++;
        const uint32_t a = (uint32_t)n, b = (uint32_t)d;
        uint32_t q;
        if (b != 0u && (SoftDiv::divMod<uint32_t>(a, b, q) != a / b || q != a % b)) bad++;
    };
    for (int i = 0; i < ne; i++) for (int k = 0; k < ne; k++) one(e[i], e[k]);
    for (long i = 0; i < 20000000; i++) one(rnd() >> (rnd() & 63u), rnd() >> (rnd() & 63u));
    uint32_t r;
    if (SoftDiv::divMod<uint32_t>(7u, 0u, r) != 0xFFFFFFFFu || r != 7u) bad++;

    const char *t[] = {"0", "42", " -7x", "+9", "0x1F", "0xg", "0x", "017", "08", "", "-", "abc", "4294967295", "4294967296",
                       "99999999999", "ff", "FFg", "\t12 ", "2147483648", "-2147483648", "1.5"};
    const int b[] = {0, 10, 16, 8};
    for (const char *c : t) for (int k : b) {
        char *x, *y; bool neg, over;
        const uint32_t v = SoftDiv::parse(c, &x, (uint32_t)k, neg, over);
        const uint32_t u = over ? 0xFFFFFFFFu : neg ? 0u - v : v;
        const unsigned long h = strtoul(c, &y, k);
        if (u != (uint32_t)h || (x != y && strcmp(c, "0x") != 0 && strcmp(c, "0xg") != 0)) {
            printf("strtoul \"%s\" base %d: %u/%d, PC %lu/%d\n", c, k, u, (int)(x - c), h, (int)(y - c)); bad++;
        }
    }
    printf("softdiv_test: %s, %ld wrong\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
