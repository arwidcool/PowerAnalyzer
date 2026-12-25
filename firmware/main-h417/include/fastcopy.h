/*
 * fastcopy.h - memcpy by words. The toolchain's memcpy copies a byte a turn, and the sample stream passes it twice.
 * No misaligned access: a source that is not in step with the target is shifted together from aligned words, and only
 * words that hold a wanted byte are read. Tested by test/copy_test.cpp, used by src/system/Memcpy_h417.cpp.
 */
#pragma once

#include <stdint.h>

namespace FastCopy {

#if defined(__GNUC__)
typedef uint32_t __attribute__((may_alias)) Word;
#else
typedef uint32_t Word;
#endif

inline void copy(uint8_t *d, const uint8_t *s, uint32_t n)
{
    if (n >= 16u) {
        while ((uintptr_t)d & 3u) {
            *d++ = *s++;
            n--;
        }
        Word          *w  = reinterpret_cast<Word *>(d);
        const uint32_t sh = ((uint32_t)(uintptr_t)s & 3u) * 8u;
        const Word    *p  = reinterpret_cast<const Word *>((uintptr_t)s & ~(uintptr_t)3u);
        const uint32_t all = n & ~3u;
        if (sh == 0u) {
            for (; n >= 32u; n -= 32u, w += 8, p += 8) {
                const uint32_t a = p[0], b = p[1], c = p[2], e = p[3];
                w[0] = a; w[1] = b; w[2] = c; w[3] = e;
                const uint32_t f = p[4], g = p[5], h = p[6], i = p[7];
                w[4] = f; w[5] = g; w[6] = h; w[7] = i;
            }
            for (; n >= 4u; n -= 4u) {
                *w++ = *p++;
            }
        } else {
            const uint32_t up = 32u - sh;
            uint32_t       a  = *p++;
            for (; n >= 16u; n -= 16u, w += 4, p += 4) {
                const uint32_t b = p[0], c = p[1], e = p[2], f = p[3];
                w[0] = a >> sh | b << up;
                w[1] = b >> sh | c << up;
                w[2] = c >> sh | e << up;
                w[3] = e >> sh | f << up;
                a    = f;
            }
            for (; n >= 4u; n -= 4u) {
                const uint32_t b = *p++;
                *w++ = a >> sh | b << up;
                a    = b;
            }
        }
        d += all;
        s += all;
    }
    while (n != 0u) {
        *d++ = *s++;
        n--;
    }
}

}  // namespace FastCopy
