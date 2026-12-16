/*
 * SoftDiv.h - division without the hardware divide instruction, for the V5F image. Portable: test/softdiv_test.cpp.
 *
 * Why (bench 2026-12-16, HW26-run-log): the V5F core stopped for good around a divu that was still running when
 * interrupts came back on. No trap, no reset, output left as it was. One code layout, only micros() changed: with the
 * divide in flight 39 of 40 runs stopped, with it finished first or without a divide 0 of 25 [V]. The cause is not
 * known. Branch prediction off (v5f/runctl_v5f.S) does not cure it: 5 of 6 runs still stopped [V].
 * The V5F is built with -mno-div, these replace the library's own divides, and tools/size_budget.py fails the build
 * on any divide instruction in the image. Divide by 0 gives the hardware's answer: quotient all ones, rest = n.
 */
#pragma once
#include <stdint.h>

namespace SoftDiv {

#if defined(_MSC_VER)
inline uint32_t clz(uint32_t v) { uint32_t n = 0u; while (!(v & 0x80000000u)) { v <<= 1; n++; } return n; }
#else
inline uint32_t clz(uint32_t v) { return (uint32_t)__builtin_clz(v); }
#endif
inline uint32_t clz(uint64_t v) { return (v >> 32) ? clz((uint32_t)(v >> 32)) : 32u + clz((uint32_t)v); }

/* Shift and subtract, one step per quotient bit. T = uint32_t or uint64_t. */
template <typename T>
inline T divMod(T n, T d, T &rest)
{
    if (d == 0u) {
        rest = n;
        return (T)~(T)0u;
    }
    T q = 0u;
    if (n >= d) {
        uint32_t shift = clz(d) - clz(n);
        d              = (T)(d << shift);
        for (;;) {
            q = (T)(q << 1);
            if (n >= d) {
                n = (T)(n - d);
                q = (T)(q | 1u);
            }
            if (shift == 0u) {
                break;
            }
            shift--;
            d = (T)(d >> 1);
        }
    }
    rest = n;
    return q;
}

inline uint64_t divMod64(uint64_t n, uint64_t d, uint64_t &rest)
{
    if (((n | d) >> 32) == 0u && d != 0u) {
        uint32_t       r;
        const uint32_t q = divMod<uint32_t>((uint32_t)n, (uint32_t)d, r);
        rest             = r;
        return q;
    }
    return divMod<uint64_t>(n, d, rest);
}

/* C strtoul: blanks, sign, 0x and 0 prefixes with base 0 or 16, ULONG_MAX on overflow. errno is not set. */
inline uint32_t parse(const char *s, char **end, uint32_t base, bool &neg, bool &over)
{
    const char *p = s;
    while (*p == ' ' || (*p >= '\t' && *p <= '\r')) {
        p++;
    }
    neg = *p == '-';
    if (*p == '-' || *p == '+') {
        p++;
    }
    const auto digit = [](char c) -> uint32_t {
        return c >= '0' && c <= '9' ? (uint32_t)(c - '0')
             : c >= 'a' && c <= 'z' ? (uint32_t)(c - 'a') + 10u
             : c >= 'A' && c <= 'Z' ? (uint32_t)(c - 'A') + 10u : 99u;
    };
    if ((base == 0u || base == 16u) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit(p[2]) < 16u) {
        p += 2;
        base = 16u;
    } else if (base == 0u) {
        base = *p == '0' ? 8u : 10u;
    }
    uint32_t v   = 0u;
    bool     any = false;
    over         = false;
    for (uint32_t g = digit(*p); g < base; g = digit(*++p)) {
        const uint64_t w = (uint64_t)v * base + g;
        over             = over || (w >> 32) != 0u;
        v                = (uint32_t)w;
        any              = true;
    }
    if (end) {
        *end = const_cast<char *>(any ? p : s);
    }
    return v;
}

}  // namespace SoftDiv
