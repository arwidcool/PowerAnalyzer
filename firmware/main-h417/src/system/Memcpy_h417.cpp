/*
 * system/Memcpy_h417.cpp - the V5F image's memcpy, see fastcopy.h. It takes the place of the C library's.
 */
#include <stddef.h>

#include "fastcopy.h"

/* the loops below must not be turned into a call of memcpy */
extern "C" __attribute__((optimize("no-tree-loop-distribute-patterns"), used)) void *memcpy(void *d, const void *s, size_t n)
{
    FastCopy::copy(static_cast<uint8_t *>(d), static_cast<const uint8_t *>(s), (uint32_t)n);
    return d;
}
