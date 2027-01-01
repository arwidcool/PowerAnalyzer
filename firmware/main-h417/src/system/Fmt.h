/*
 * system/Fmt.h - the console's formatter (flash budget: no printf family where a small formatter does).
 * newlib's vsnprintf pulls in about 1.6 KB (_svfprintf_r, _printf_i, _printf_common); this is a fraction of that.
 *
 * Supports what the firmware uses: %s %c %d %i %u %x %X %%, flags - 0 space +, width and precision (also *),
 * length h l z. No floats (Debug::fixed prints fixed point), no %p, no %n.
 * Returns the length the whole output WOULD have, as C's vsnprintf, and always ends the buffer with 0.
 */
#pragma once

#include <stdarg.h>
#include <stddef.h>

#if defined(__GNUC__)
#define FMT_PRINTF(a, b) __attribute__((format(printf, a, b)))
#else
#define FMT_PRINTF(a, b)
#endif

namespace Fmt {

/* A text, one byte after the other. In the V5F's flash a byte from 0x80 on is a pair of them (tools/fmt_pack.py): every text that is
 * only printed lies there like this. One from RAM is as it is. */
struct Text {
    const unsigned char *f;
    unsigned char        wait[12];   /* DEEP of the tool */
    unsigned char        n = 0u;
    char                 c;
    const unsigned short *pairs;     /* nullptr: not folded */

    explicit Text(const char *s);
    Text(const char *s, const unsigned short *table) : f((const unsigned char *)s), pairs(table) { ++*this; }
    char operator*() const { return c; }
    void operator++();
};

int vformat(char *buf, size_t n, const char *fmt, va_list ap);
int format(char *buf, size_t n, const char *fmt, ...) FMT_PRINTF(3, 4);

}  // namespace Fmt
