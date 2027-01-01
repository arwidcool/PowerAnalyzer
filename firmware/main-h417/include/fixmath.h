/*
 * fixmath.h - exact scaled integer maths in 32 bits (flash budget: no 64-bit division where 32 bits fit;
 * __udivdi3 and __divdi3 are 1.9 KB).
 *
 * mulDiv<NUM, DEN, MAX>(a) = floor(a * NUM / DEN), the same value the 64-bit expression gives, for 0 <= a <= MAX.
 * NUM / DEN is reduced at compile time; a product that could pass 32 bits is split (a = q * DEN + r) and a static_assert
 * proves every intermediate fits. a above MAX is clamped to MAX: MAX is the hardware bound (a reference, a full scale).
 * Host test: test/fixmath_test.cpp checks every function here against the 64-bit expression over its whole range.
 */
#pragma once

#include <stdint.h>

namespace Fix {

constexpr uint32_t gcd(uint32_t a, uint32_t b) { return b == 0u ? a : gcd(b, a % b); }

constexpr uint64_t kU32 = 0xFFFFFFFFull;

/* floor(a / D) for any a, D known when compiled. The build is for size and has no divide instruction, so a plain a / D
 * calls the software divider, one step per bit: up to 1 us. This is one multiply. Granlund and Montgomery: M = floor(2^32 * (2^L - D) / D) + 1, 2^L >= D. */
template <uint32_t D>
constexpr uint32_t div(uint32_t a)
{
    static_assert(D != 0u && D <= 0x80000000u, "D");
    if constexpr ((D & (D - 1u)) == 0u) {
        uint32_t s = 0u;
        while ((1u << s) != D) {
            s++;
        }
        return a >> s;
    } else {
        constexpr uint32_t L = [] {
            uint32_t l = 0u;
            while ((1ull << l) < D) {
                l++;
            }
            return l;
        }();
        constexpr uint32_t M = (uint32_t)((((1ull << L) - D) << 32) / D + 1u);
        const uint32_t     t = (uint32_t)(((uint64_t)a * M) >> 32);
        return (((a - t) >> 1) + t) >> (L - 1u);
    }
}

/* a / D for a signed a: toward zero, as C divides */
template <uint32_t D>
constexpr int32_t divS(int32_t a)
{
    return a < 0 ? (int32_t)(0u - div<D>(0u - (uint32_t)a)) : (int32_t)div<D>((uint32_t)a);
}

/* floor(a * NUM / DEN) */
template <uint32_t NUM, uint32_t DEN, uint32_t MAX>
constexpr uint32_t mulDiv(uint32_t a)
{
    constexpr uint32_t g = gcd(NUM, DEN), n = NUM / g, d = DEN / g;
    static_assert(DEN != 0u, "DEN 0");
    a = a > MAX ? MAX : a;
    if constexpr ((uint64_t)MAX * n <= kU32) {
        return div<d>(a * n);
    } else {
        static_assert((uint64_t)(d - 1u) * n <= kU32, "split remainder product passes 32 bits");
        static_assert((uint64_t)(MAX / d) * n + (uint64_t)(d - 1u) * n / d <= kU32, "result passes 32 bits");
        const uint32_t q = div<d>(a);
        return q * n + div<d>((a - q * d) * n);
    }
}

/* floor(a * NUM / DEN + 1/2): rounded to nearest, halves up */
template <uint32_t NUM, uint32_t DEN, uint32_t MAX>
constexpr uint32_t mulDivRound(uint32_t a)
{
    constexpr uint32_t g = gcd(NUM, DEN), n = NUM / g, d = DEN / g;
    a = a > MAX ? MAX : a;
    static_assert((uint64_t)(d - 1u) * n * 2u + d <= kU32, "rounded remainder product passes 32 bits");
    static_assert((uint64_t)(MAX / d) * n + n <= kU32, "result passes 32 bits");
    const uint32_t q = div<d>(a);
    return q * n + div<2u * d>((a - q * d) * n * 2u + d);
}

/* Signed: C division, toward zero, as the int64 expression. |a| <= MAX. */
template <uint32_t NUM, uint32_t DEN, uint32_t MAX>
inline int32_t mulDivS(int32_t a)
{
    static_assert(MAX <= 0x7FFFFFFFu, "MAX fits int32");
    const uint32_t m = a < 0 ? 0u - (uint32_t)a : (uint32_t)a;
    const uint32_t r = mulDiv<NUM, DEN, MAX>(m);
    return a < 0 ? -(int32_t)r : (int32_t)r;
}

/* floor(d * 10^digits / m) for a variable m, 0 < m <= 429496729 (r * 10 stays in 32 bits): long division, one digit
 * per step. The caller keeps d / m * 10^digits under 2^32. */
inline uint32_t ratio(uint32_t d, uint32_t m, uint8_t digits)
{
    if (m == 0u || m > 0x19999999u) {
        return 0u;
    }
    uint32_t out = d / m, r = d % m;
    for (uint8_t i = 0; i < digits; i++) {   /* digits steps: arithmetic, not a wait */
        r *= 10u;
        out = out * 10u + r / m;
        r %= m;
    }
    return out;
}

}  // namespace Fix
