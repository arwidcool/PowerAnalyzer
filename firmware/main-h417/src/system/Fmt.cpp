#include "pa_cold.h"
#include "system/Fmt.h"

#include <stdint.h>

#if defined(Core_V5F) || defined(PA_FMT_FOLDED)
#include "system/FmtPairs.h"
#define PA_FOLDED 1
#else
#define PA_FOLDED 0
#endif

namespace {

struct Out {
    char  *buf;
    size_t n;
    size_t len;

    void put(char c)
    {
        if (len + 1u < n) {
            buf[len] = c;
        }
        len++;
    }
    void pad(char c, int k)
    {
        while (k-- > 0) {   /* width padding: bounded by the format's width, not a wait */
            put(c);
        }
    }
};

#if PA_FOLDED
/* The format, one byte after the other. From 0x80 on a byte is a pair of them (tools/fmt_pack.py) */
struct In {
    const uint8_t *f;
    uint8_t        wait[12];   /* DEEP of the tool */
    uint8_t        n = 0u;
    char           c;

    explicit In(const char *s) : f((const uint8_t *)s) { ++*this; }
    char operator*() const { return c; }
    void operator++()
    {
        uint32_t x = n != 0u ? wait[--n] : *f++;
        while (x >= 0x80u) {
            x         = kFmtPairs[x - 0x80u];
            wait[n++] = (uint8_t)(x >> 8);
            x &= 0xFFu;
        }
        c = (char)x;
    }
    /* What is no conversion, up to the next one or the end. All in registers: most of a text goes through here */
    void plain(Out &o)
    {
        const uint8_t *p   = f;
        uint32_t       k   = n, x = (uint8_t)c;
        size_t         len = o.len;
        while (x != '%' && x != 0u) {
            if (len + 1u < o.n) {
                o.buf[len] = (char)x;
            }
            len++;
            x = k != 0u ? wait[--k] : *p++;
            while (x >= 0x80u) {
                const uint32_t two = kFmtPairs[x - 0x80u];
                wait[k++]          = (uint8_t)(two >> 8);
                x                  = two & 0xFFu;
            }
        }
        o.len = len;
        f     = p;
        n     = (uint8_t)k;
        c     = (char)x;
    }
};
#else
struct In {
    const char *f;
    explicit In(const char *s) : f(s) {}
    char operator*() const { return *f; }
    void operator++() { ++f; }
    void plain(Out &o)
    {
        for (; *f != '%' && *f != '\0'; ++f) {
            o.put(*f);
        }
    }
};
#endif

int readNum(In &f, va_list &ap)
{
    if (*f == '*') {
        ++f;
        return va_arg(ap, int);
    }
    int v = 0;
    while (*f >= '0' && *f <= '9') {
        v = v * 10 + (*f - '0');
        ++f;
    }
    return v;
}

}  // namespace

namespace Fmt {

Text::Text(const char *s) : Text(s,
#if defined(Core_V5F)
    (uintptr_t)s < 0x20000000u ? kFmtPairs :
#endif
    nullptr) {}

void Text::operator++()
{
    uint32_t x = n != 0u ? wait[--n] : *f++;
    while (x >= 0x80u && pairs != nullptr) {
        x         = pairs[x - 0x80u];
        wait[n++] = (uint8_t)(x >> 8);
        x &= 0xFFu;
    }
    c = (char)x;
}

int vformat(char *buf, size_t n, const char *fmt, va_list apIn)
{
    va_list ap;
    va_copy(ap, apIn);
    Out o{buf, n, 0u};
    for (In f(fmt);; ++f) {
        f.plain(o);
        if (*f == '\0') {
            break;
        }
        ++f;
        bool left = false, zero = false, space = false, plus = false;
        for (;; ++f) {
            if (*f == '-') left = true;
            else if (*f == '0') zero = true;
            else if (*f == ' ') space = true;
            else if (*f == '+') plus = true;
            else break;
        }
        int width = readNum(f, ap);
        if (width < 0) {
            left  = true;
            width = -width;
        }
        int prec = -1;
        if (*f == '.') {
            ++f;
            prec = readNum(f, ap);
        }
        char len = 0;
        while (*f == 'h' || *f == 'l' || *f == 'z') {
            len = *f;
            ++f;
        }
        const char conv = *f;
        if (conv == '\0') {
            break;
        }
        if (conv == '%') {
            o.put('%');
            continue;
        }
        if (conv == 's' || conv == 'c') {
            char        ch = 0;
            const char *s;
            int         sl = 0;
            if (conv == 'c') {
                ch = (char)va_arg(ap, int);
                s  = &ch;
                sl = 1;
            } else {
                s = va_arg(ap, const char *);
                if (!s) {
                    s = "(null)";
                }
                for (Text g(s); *g && (prec < 0 || sl < prec); ++g) {
                    sl++;
                }
            }
            if (!left) o.pad(' ', width - sl);
            if (conv == 'c') {
                o.put(ch);
            } else {
                Text g(s);
                for (int i = 0; i < sl; i++, ++g) o.put(*g);
            }
            if (left) o.pad(' ', width - sl);
            continue;
        }
        uint32_t v;
        char     sign = 0;
        if (conv == 'd' || conv == 'i') {
            const long sv = len == 'l' ? va_arg(ap, long) : (long)va_arg(ap, int);
            const long sh = len == 'h' ? (long)(short)sv : sv;
            v             = sh < 0 ? 0u - (uint32_t)sh : (uint32_t)sh;
            sign          = sh < 0 ? '-' : plus ? '+' : space ? ' ' : 0;
        } else if (conv == 'u' || conv == 'x' || conv == 'X') {
            v = len == 'l' ? (uint32_t)va_arg(ap, unsigned long) : len == 'z' ? (uint32_t)va_arg(ap, size_t)
                                                                               : (uint32_t)va_arg(ap, unsigned);
            if (len == 'h') {
                v &= 0xFFFFu;
            }
        } else {   /* unknown conversion: print it as written */
            o.put('%');
            o.put(conv);
            continue;
        }
        const uint32_t base = conv == 'x' || conv == 'X' ? 16u : 10u;
        const char    *dig  = conv == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
        char           t[10];
        int            tl = 0;
        while (v != 0u) {
            t[tl++] = dig[v % base];
            v /= base;
        }
        if (prec < 0 && tl == 0) {
            t[tl++] = '0';
        }
        const int digits = tl > prec ? tl : prec;
        const int body   = digits + (sign ? 1 : 0);
        const bool zpad  = zero && !left && prec < 0;
        if (!left && !zpad) o.pad(' ', width - body);
        if (sign) o.put(sign);
        if (zpad) o.pad('0', width - body);
        o.pad('0', digits - tl);
        for (int i = tl - 1; i >= 0; i--) o.put(t[i]);
        if (left) o.pad(' ', width - body);
    }
    if (n != 0u) {
        buf[o.len < n ? o.len : n - 1u] = '\0';
    }
    va_end(ap);
    return (int)o.len;
}

PA_HOT int format(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const int r = vformat(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

}  // namespace Fmt
