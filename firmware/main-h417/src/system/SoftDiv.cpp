/*
 * SoftDiv.cpp - the compiler's division calls and strtoul/strtol for the V5F image, without a divide instruction.
 * Why: SoftDiv.h.
 */
#if defined(CH32H417) && defined(Core_V5F)

#include "pa_cold.h"
#include "system/SoftDiv.h"
#include "pa_cold.h"

extern "C" {

unsigned long strtoul(const char *s, char **end, int base);
long          strtol(const char *s, char **end, int base);

uint32_t __udivsi3(uint32_t n, uint32_t d)
{
    uint32_t r;
    return SoftDiv::divMod<uint32_t>(n, d, r);
}

uint32_t __umodsi3(uint32_t n, uint32_t d)
{
    uint32_t r;
    (void)SoftDiv::divMod<uint32_t>(n, d, r);
    return r;
}

int32_t __divsi3(int32_t n, int32_t d)
{
    uint32_t       r;
    const uint32_t q = SoftDiv::divMod<uint32_t>(n < 0 ? 0u - (uint32_t)n : (uint32_t)n,
                                                 d < 0 ? 0u - (uint32_t)d : (uint32_t)d, r);
    return (int32_t)(d != 0 && (n ^ d) < 0 ? 0u - q : q);
}

int32_t __modsi3(int32_t n, int32_t d)
{
    uint32_t r;
    (void)SoftDiv::divMod<uint32_t>(n < 0 ? 0u - (uint32_t)n : (uint32_t)n, d < 0 ? 0u - (uint32_t)d : (uint32_t)d, r);
    return (int32_t)(n < 0 ? 0u - r : r);
}

uint64_t __udivdi3(uint64_t n, uint64_t d)
{
    uint64_t r;
    return SoftDiv::divMod64(n, d, r);
}

uint64_t __umoddi3(uint64_t n, uint64_t d)
{
    uint64_t r;
    (void)SoftDiv::divMod64(n, d, r);
    return r;
}

int64_t __divdi3(int64_t n, int64_t d)
{
    uint64_t       r;
    const uint64_t q = SoftDiv::divMod64(n < 0 ? 0u - (uint64_t)n : (uint64_t)n, d < 0 ? 0u - (uint64_t)d : (uint64_t)d, r);
    return (int64_t)(d != 0 && (n ^ d) < 0 ? 0u - q : q);
}

int64_t __moddi3(int64_t n, int64_t d)
{
    uint64_t r;
    (void)SoftDiv::divMod64(n < 0 ? 0u - (uint64_t)n : (uint64_t)n, d < 0 ? 0u - (uint64_t)d : (uint64_t)d, r);
    return (int64_t)(n < 0 ? 0u - r : r);
}

PA_COLD unsigned long strtoul(const char *s, char **end, int base)
{
    bool           neg, over;
    const uint32_t v = SoftDiv::parse(s, end, (uint32_t)base, neg, over);
    return over ? 0xFFFFFFFFu : neg ? 0u - v : v;
}

PA_COLD long strtol(const char *s, char **end, int base)
{
    bool           neg, over;
    const uint32_t v = SoftDiv::parse(s, end, (uint32_t)base, neg, over);
    if (over || v > (neg ? 0x80000000u : 0x7FFFFFFFu)) {
        return neg ? INT32_MIN : INT32_MAX;
    }
    return (long)(neg ? 0u - v : v);
}

}  // extern "C"

#endif  /* CH32H417 && Core_V5F */
