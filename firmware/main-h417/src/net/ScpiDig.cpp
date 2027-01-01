#include "net/ScpiDig.h"

#include <string.h>

#include "board/DigIo.h"
#include "pa_cold.h"
#include "system/Fmt.h"

namespace {

using Scpi::Session;

enum Id : uint8_t { kPuls, kMode, kSpiConf, kSpiTran, kI2cConf, kI2cScan, kI2cWrit, kI2cRead, kI2cWrrd, kI2cFree, kUartConf, kUartWrit, kUartRead, kUartTime, kTime, kIds };
enum : uint8_t { kSet = 1u, kQry = 2u, kArg = 4u /* the question has values too */ };
struct Cmd {
    const char *hdr;   /* behind DIGital: */
    uint8_t     f;
};
PA_COLD_DATA const Cmd kCmds[kIds] = {
    {"PULSe", kSet}, {"MODE", kSet | kQry},
    {"SPI:CONFigure", kSet | kQry}, {"SPI:TRANsfer", kQry | kArg},
    {"I2C:CONFigure", kSet | kQry}, {"I2C:SCAN", kQry}, {"I2C:WRITe", kSet}, {"I2C:READ", kQry | kArg}, {"I2C:WRRD", kQry | kArg}, {"I2C:FREE", kSet | kQry},
    {"UART:CONFigure", kSet | kQry}, {"UART:WRITe", kSet}, {"UART:READ", kQry}, {"UART:TREAd", kQry}, {"TIME", kQry},
};
PA_COLD_DATA const char *const kBus[4] = {"OFF", "SPI", "I2C", "UART"};

inline char up(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

/* one part of a header, short or long form. Both go on behind it when it is the same. */
PA_COLD bool part(const char *&p, const char *&h)
{
    const char *a = p, *b = h;
    bool        same = true;
    while (*a != '\0' && *a != ':' && !(*a >= 'a' && *a <= 'z')) {
        same = same && up(*b) == *a;
        b += *b != '\0' ? 1 : 0;
        a++;
    }
    if (!same) {
        return false;
    }
    if (*b != '\0' && *b != ':') {   /* the long form, all of it */
        for (; *a != '\0' && *a != ':'; a++, b++) {
            if (up(*b) != up(*a)) {
                return false;
            }
        }
    }
    while (*a != '\0' && *a != ':') {
        a++;
    }
    p = a;
    h = b;
    return *b == '\0' || *b == ':';
}

PA_COLD bool same(const char *p, const char *h)
{
    while (part(p, h)) {
        if (*p == '\0' || *h == '\0') {
            return *p == *h;
        }
        p++;
        h++;
    }
    return false;
}

PA_COLD uint8_t find(const char *h)
{
    static PA_COLD_DATA const char kRoot[] = "DIGital";
    const char *r = kRoot;
    if (!part(r, h) || *h != ':') {
        return kIds;
    }
    h++;
    uint8_t i = 0u;
    while (i < kIds && !same(kCmds[i].hdr, h)) {
        i++;
    }
    return i;
}

/* ---------------------------------------------------------------- values */

/* The values of a line. bad() once: the first error counts. */
struct Args {
    char   *p;
    int16_t e;

    char *next()
    {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            e = e != 0 ? e : (int16_t)-109;
            return p;
        }
        char *const t = p;
        while (*p != '\0' && *p != ',') {
            p++;
        }
        char *z = p;
        if (*p == ',') {
            *p++ = '\0';
        }
        while (z > t && (z[-1] == ' ' || z[-1] == '\t')) {
            *--z = '\0';
        }
        return t;
    }
    uint32_t number(uint32_t lo, uint32_t hi)
    {
        const char *t   = next();
        const bool  hex = t[0] == '0' && up(t[1]) == 'X';
        uint32_t    v = 0u, n = 0u;
        for (t += hex ? 2 : 0; *t != '\0'; t++, n++) {
            const char     c = up(*t);
            const uint32_t d = c >= '0' && c <= '9' ? (uint32_t)(c - '0') : hex && c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 99u;
            if (d == 99u) {
                e = e != 0 ? e : (int16_t)-104;
                return lo;
            }
            v = v > 100000000u ? v : v * (hex ? 16u : 10u) + d;   /* far over every limit already */
        }
        if (n == 0u || v < lo || v > hi) {
            e = e != 0 ? e : n == 0u ? (int16_t)-109 : (int16_t)-222;
            return lo;
        }
        return v;
    }
    /* words: "A,B,C". The place of the one given. */
    uint8_t word(const char *words)
    {
        const char *t = next();
        for (uint8_t k = 0u;; k++) {
            const char *a = words, *b = t;
            while (*a != '\0' && *a != ',' && up(*b) == *a) {
                a++;
                b++;
            }
            if ((*a == '\0' || *a == ',') && *b == '\0') {
                return k;
            }
            while (*words != '\0' && *words != ',') {
                words++;
            }
            if (*words++ == '\0') {
                e = e != 0 ? e : (int16_t)-224;
                return 0u;
            }
        }
    }
    /* pairs of hex digits */
    uint16_t bytes(uint8_t (&d)[DigIo::kMaxBytes])
    {
        const char *t = next();
        uint32_t    n = 0u;
        for (; t[0] != '\0'; t += 2, n++) {
            uint32_t v = 0u;
            for (uint8_t k = 0u; k < 2u; k++) {
                const char c = up(t[k]);
                const bool l = c >= 'A' && c <= 'F';
                if (!l && !(c >= '0' && c <= '9')) {
                    e = e != 0 ? e : (int16_t)-104;
                    return 0u;
                }
                v = v << 4 | (uint32_t)(l ? c - 'A' + 10 : c - '0');
            }
            if (n >= sizeof(d)) {
                e = e != 0 ? e : (int16_t)-222;
                return 0u;
            }
            d[n] = (uint8_t)v;
        }
        return (uint16_t)n;
    }
    bool end()   /* no value too many */
    {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        e = e == 0 && *p != '\0' ? (int16_t)-108 : e;
        return e == 0;
    }
};

PA_COLD void number(Session &s, uint32_t v)
{
    char b[12];
    Fmt::format(b, sizeof(b), "%lu", (unsigned long)v);
    Scpi::answer(s, b);
}

/* onto the answer as it is, without a ';' before */
PA_COLD void add(Session &s, const uint8_t *d, uint32_t n)
{
    static PA_COLD_DATA const char kHex[] = "0123456789ABCDEF";
    for (uint32_t i = 0u; i < n && s.outN < CFG_SCPI_OUT - 4u; i++) {
        s.out[s.outN++] = kHex[d[i] >> 4];
        s.out[s.outN++] = kHex[d[i] & 15u];
    }
}

PA_COLD void put(Session &s, const char *t)
{
    for (; *t != '\0' && s.outN < CFG_SCPI_OUT - 2u; t++) {
        s.out[s.outN++] = *t;
    }
}
PA_COLD void more(Session &s, uint32_t v)
{
    char b[12];
    Fmt::format(b, sizeof(b), ",%lu", (unsigned long)v);
    put(s, b);
}

/* Received bytes that fit behind head more characters, two each: the others stay for the next question. 0xFFFF: not even the head fits */
PA_COLD uint16_t fits(Session &s, uint16_t head, uint16_t most)
{
    const uint32_t used = (uint32_t)s.outN + head + 4u;   /* add() keeps 4 free */
    if (used > CFG_SCPI_OUT) {
        Scpi::error(s, -221, "answer too long, ask alone");
        return 0xFFFFu;
    }
    const uint32_t n = (CFG_SCPI_OUT - used) / 2u;
    return n < most ? (uint16_t)n : most;
}

PA_COLD void result(Session &s, const DigIo::Res &r)
{
    if (r.code < 0) {
        Scpi::error(s, r.code, r.why);
    }
}

PA_COLD void scanned(Session &s, const uint8_t *map)
{
    char     b[8];
    uint16_t found = 0u;
    for (uint8_t a = 0u; a < 128u; a++) {
        if ((map[a >> 3] >> (a & 7u) & 1u) == 0u) {
            continue;
        }
        Fmt::format(b, sizeof(b), found++ != 0u ? ",%u" : "%u", (unsigned)a);
        if (found == 1u) {
            Scpi::answer(s, b);
        } else {
            for (const char *t = b; *t != '\0' && s.outN < CFG_SCPI_OUT - 2u; t++) {
                s.out[s.outN++] = *t;
            }
        }
    }
    if (found == 0u) {
        Scpi::answer(s, "NONE");
    }
}

PA_COLD void config(Session &s, uint8_t id)
{
    char b[40];
    if (id == kSpiConf) {
        static PA_COLD_DATA const char *const kCs[3] = {"LOW", "HIGH", "NONE"};
        const DigIo::Spi &c = DigIo::spi();
        Fmt::format(b, sizeof(b), "%lu,%u,%s,%s", (unsigned long)c.hz, (unsigned)c.mode, c.lsb ? "LSB" : "MSB", kCs[c.cs < 3u ? c.cs : 0u]);
    } else {
        const DigIo::Uart &c = DigIo::uart();
        Fmt::format(b, sizeof(b), "%lu,%u,%c,%u", (unsigned long)c.baud, (unsigned)c.bits, c.parity, (unsigned)c.stop);
    }
    Scpi::answer(s, b);
}

/* A transfer, begun. Its values are read again when the bus had no time yet: they stay in the line. */
PA_COLD void begin(Session &s, uint8_t id, char *arg)
{
    char       head[40];   /* the numbers before the bytes: Args cuts them up, the line stays whole */
    uint8_t    d[DigIo::kMaxBytes];
    const bool i2c = id == kI2cWrit || id == kI2cRead || id == kI2cWrrd, hex = id != kI2cScan && id != kI2cRead && id != kI2cFree;
    char      *b   = arg + strlen(arg);   /* the bytes: behind the last ',' */
    if (hex) {
        while (b > arg && (!i2c || b[-1] != ',')) {
            b--;
        }
        if (i2c && b == arg) {
            b = arg + strlen(arg);
        }
    }
    const size_t n = (size_t)(b - arg);
    if (n >= sizeof(head)) {
        Scpi::error(s, -222);
        return;
    }
    memcpy(head, arg, n);
    head[n] = '\0';
    Args       a{head, 0};
    uint8_t    addr = 0u;
    uint16_t   nw = 0u, nr = 0u;
    if (i2c) {
        addr = (uint8_t)a.number(0u, 127u);
        nr   = id != kI2cWrit ? (uint16_t)a.number(1u, DigIo::kMaxBytes) : (uint16_t)0u;
    }
    if (a.end() && hex) {
        a.p = b;
        nw  = a.bytes(d);
    }
    if (!a.end()) {
        Scpi::error(s, a.e);
        return;
    }
    const DigIo::Res r = id == kUartWrit ? DigIo::uartSend(d, nw)
                                         : DigIo::start(&s, id == kSpiTran ? DigIo::Do::Spi : id == kI2cScan ? DigIo::Do::Scan : id == kI2cFree ? DigIo::Do::Free : DigIo::Do::I2c, addr, d, nw, nr);
    if (r.code < 0) {
        result(s, r);
    } else if (r.code == DigIo::kWait || id != kUartWrit) {
        s.wait = Scpi::Wait::Dig;
        s.what = (uint8_t)(id | (r.code == DigIo::kWait ? 0u : 0x80u));   /* bit 7: it is on its way */
        s.parV = (uint32_t)(arg - s.in);
    }
}

}  // namespace

namespace ScpiDig {

PA_COLD bool waited(Session &s)
{
    const uint8_t id = (uint8_t)(s.what & 0x7Fu);
    if ((s.what & 0x80u) == 0u) {
        s.wait = Scpi::Wait::None;
        begin(s, id, s.in + s.parV);
        return s.wait == Scpi::Wait::None;
    }
    DigIo::Res     r{0, nullptr};
    const uint8_t *rx = nullptr;
    uint16_t       n  = 0u;
    if (!DigIo::done(&s, r, rx, n)) {
        return false;
    }
    s.wait = Scpi::Wait::None;
    if (r.code < 0) {
        result(s, r);
    } else if (id == kI2cScan) {
        scanned(s, rx);
    } else if (id != kI2cWrit && id != kI2cFree) {
        Scpi::answer(s, "");
        add(s, rx, n);
    }
    return true;
}

PA_COLD void end(Session &s) { DigIo::drop(&s); }

PA_COLD void pins(Session &s, bool out, bool q, char *arg)
{
    if (q) {
        number(s, out ? DigIo::out() : DigIo::dir());
        return;
    }
    Args           a{arg, 0};
    const uint32_t m = a.number(0u, 255u), v = out ? a.number(0u, 255u) : 0u;
    if (!a.end()) {
        Scpi::error(s, a.e);
    } else if (out) {
        DigIo::out((uint8_t)m, (uint8_t)v);
    } else {
        result(s, DigIo::dir((uint8_t)m));
    }
}

PA_COLD bool unit(Session &s, const char *hdr, bool q, char *arg)
{
    const bool top = *hdr == ':';
    uint8_t    id  = find(top ? hdr + 1 : hdr);
    char       full[72];
    if (id == kIds && !top && s.path[0] != '\0' && strlen(s.path) + strlen(hdr) + 2u <= sizeof(full)) {   /* the path of the unit before */
        Fmt::format(full, sizeof(full), "%s:%s", s.path, hdr);
        hdr = full;
        id  = find(full);
    }
    if (id == kIds) {
        return false;
    }
    hdr = top ? hdr + 1 : hdr;
    size_t n = 0u;   /* up to its last ':' */
    for (size_t k = 0u; hdr[k] != '\0'; k++) {
        n = hdr[k] == ':' ? k : n;
    }
    if (n < sizeof(s.path)) {
        memcpy(s.path, hdr, n);
        s.path[n] = '\0';
    }
    const uint8_t f = kCmds[id].f;
    if ((f & (q ? kQry : kSet)) == 0u) {
        Scpi::error(s, -113);
        return true;
    }
    if (q && (f & kArg) == 0u && *arg != '\0') {
        Scpi::error(s, -108);
        return true;
    }
    Args a{arg, 0};
    switch (id) {
    case kMode:
        if (q) {
            Scpi::answer(s, kBus[(uint8_t)DigIo::mode() & 3u]);
        } else {
            const uint8_t b = a.word("OFF,SPI,I2C,UART");
            if (a.end()) {
                result(s, DigIo::mode((DigIo::Bus)b));
            }
        }
        break;
    case kPuls: {
        const uint32_t line = a.number(0u, 7u), us = a.number(1u, 1000000u);
        if (a.end()) {
            result(s, DigIo::pulse((uint8_t)line, us));
        }
        break;
    }
    case kI2cConf:
        if (q) {
            number(s, DigIo::i2c());
        } else {
            const uint32_t hz = a.number(DigIo::kI2cMin, DigIo::kI2cMax);
            if (a.end()) {
                DigIo::i2c(hz);
            }
        }
        break;
    case kSpiConf:
        if (q) {
            config(s, id);
        } else {
            DigIo::Spi c;
            c.hz   = a.number(DigIo::kSpiMin, DigIo::kSpiMax);
            c.mode = (uint8_t)a.number(0u, 3u);
            c.lsb  = a.word("MSB,LSB") == 1u;
            c.cs   = a.word("LOW,HIGH,NONE");
            if (a.end()) {
                DigIo::spi(c);
            }
        }
        break;
    case kUartConf:
        if (q) {
            config(s, id);
        } else {
            DigIo::Uart c;
            c.baud   = a.number(DigIo::kBaudMin, DigIo::kBaudMax);
            c.bits   = (uint8_t)a.number(7u, 8u);
            c.parity = "NEO"[a.word("N,E,O") % 3u];
            c.stop   = (uint8_t)a.number(1u, 2u);
            if (a.end()) {
                DigIo::uart(c);
            }
        }
        break;
    case kTime: {   /* run, transfers since the start, then four samples each, the newest first */
        const uint32_t n = DigIo::marks();
        number(s, DigIo::run());
        more(s, n);
        for (uint32_t i = 0u; i < n && i < DigIo::kMarks; i++) {
            const DigIo::Mark m = DigIo::mark(i);
            for (uint32_t v : m.at) {
                more(s, v);
            }
        }
        break;
    }
    case kUartTime: {   /* lost, wrong, run, pieces, bytes and end of each, the bytes in hex */
        if (DigIo::mode() != DigIo::Bus::Uart) {
            Scpi::error(s, -221, "mode is not UART");
            break;
        }
        uint8_t    d[192];
        uint32_t   lost, bad;
        uint8_t    k;
        DigIo::Got g[DigIo::kGot];
        const uint16_t most = fits(s, 48u + DigIo::kGot * 15u, sizeof(d));   /* four numbers; for a piece 3 digits, 10 and two commas */
        if (most == 0xFFFFu) {
            break;
        }
        const uint16_t n = DigIo::uartTimed(d, most, lost, bad, g, k);
        number(s, lost);
        more(s, bad);
        more(s, DigIo::run());
        more(s, k);
        for (uint8_t i = 0u; i < k; i++) {
            more(s, g[i].end);
            more(s, g[i].at);
        }
        put(s, ",");
        add(s, d, n);
        break;
    }
    case kUartRead: {
        if (DigIo::mode() != DigIo::Bus::Uart) {
            Scpi::error(s, -221, "mode is not UART");
            break;
        }
        uint8_t        d[256];
        uint32_t       lost, bad;
        const uint16_t most = fits(s, 23u, sizeof(d));   /* two numbers */
        if (most == 0xFFFFu) {
            break;
        }
        const uint16_t n = DigIo::uartTake(d, most, lost, bad);
        char           b[28];
        Fmt::format(b, sizeof(b), "%lu,%lu,", (unsigned long)lost, (unsigned long)bad);
        Scpi::answer(s, b);
        add(s, d, n);
        break;
    }
    case kI2cFree:
        if (q) {
            number(s, DigIo::freed());
            break;
        }
        begin(s, id, arg);
        return true;
    default:
        begin(s, id, arg);
        return true;
    }
    if (a.e != 0) {
        Scpi::error(s, a.e);
    }
    return true;
}

}  // namespace ScpiDig
