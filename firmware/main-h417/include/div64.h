/*
 * div64.h - a 64-bit value divided by a small number, in 32-bit steps (no __udivdi3: flash budget, AGENTS.md).
 * d under 65536: the remainder and the next 16 bits always fit 32 bits.
 */
#pragma once

#include <stdint.h>

inline uint64_t divSmall(uint64_t x, uint32_t d, uint32_t *rem = nullptr)
{
    if ((x >> 32) == 0u) {
        const uint32_t a = (uint32_t)x;
        if (rem != nullptr) {
            *rem = a % d;
        }
        return a / d;
    }
    uint64_t q = 0u;
    uint32_t r = 0u;
    for (int8_t s = 48; s >= 0; s = (int8_t)(s - 16)) {
        const uint32_t a = (r << 16) | (uint32_t)((x >> s) & 0xFFFFu);
        q = (q << 16) | (a / d);
        r = a % d;
    }
    if (rem != nullptr) {
        *rem = r;
    }
    return q;
}

inline int64_t divSigned(int64_t x, uint32_t d) { return x < 0 ? -(int64_t)divSmall((uint64_t)-x, d) : (int64_t)divSmall((uint64_t)x, d); }
