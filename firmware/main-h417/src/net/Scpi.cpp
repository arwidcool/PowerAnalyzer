/*
 * net/Scpi.cpp - see Scpi.h. The command list is kCmds.
 */
#include "net/Scpi.h"

#include <string.h>

#include "net/Net.h"
#include "pa_cold.h"
#include "system/Fmt.h"

namespace {

using Scpi::Session;
using Scpi::Wait;

enum : uint8_t { kOpcBit = 1u, kQye = 4u, kDde = 8u, kExe = 16u, kCme = 32u, kPon = 128u };
enum : uint16_t { kOperOn = 256u, kOperMeas = 16u, kOperAcq = 512u };

enum Id : uint8_t {
    cIdn, cRst, cCls, cEse, cEsr, cSre, cStb, cOpc, cWai, cTst, cTrg,
    cErr, cErrCount, cErrAll, cVers, cFault, cFaultClear, cHard, cPanel, cIpAddr, cRemote, cPreset,
    cOut, cDischarge, cVolt, cCurr, cOvp, cSense, cRange, cRangeAuto,
    cMeas, cMeasV, cMeasI, cMeasP, cAper, cAcq, cAcqRate, cAcqPort,
    cOperEv, cOperCond, cOperEn, cQuesEv, cQuesCond, cQuesEn,
};
enum : uint8_t { kSet = 1u, kQry = 2u, kArg = 4u /* the set form needs a value */ };

struct Cmd {
    char        pat[51];   /* capitals = short form, [..] = may be left out. In the table: a literal would stay in flash */
    Id          id;
    uint8_t     f;
};

/* The table and its search run from RAM: from flash one query held the main loop, and the guards in it, up to 10 ms [V]. */
const Cmd kCmds[] = {
    {"*IDN", cIdn, kQry},
    {"*RST", cRst, kSet},
    {"*CLS", cCls, kSet},
    {"*ESE", cEse, kSet | kQry | kArg},
    {"*ESR", cEsr, kQry},
    {"*SRE", cSre, kSet | kQry | kArg},
    {"*STB", cStb, kQry},
    {"*OPC", cOpc, kSet | kQry},
    {"*WAI", cWai, kSet},
    {"*TST", cTst, kQry},
    {"*TRG", cTrg, kSet},
    {"SYSTem:ERRor[:NEXT]", cErr, kQry},
    {"SYSTem:ERRor:COUNt", cErrCount, kQry},
    {"SYSTem:ERRor:ALL", cErrAll, kQry},
    {"SYSTem:VERSion", cVers, kQry},
    {"SYSTem:FAULt[:LIST]", cFault, kQry},
    {"SYSTem:FAULt:CLEar", cFaultClear, kSet},
    {"SYSTem:HARDware", cHard, kQry},
    {"SYSTem:PANel", cPanel, kQry},
    {"SYSTem:COMMunicate:LAN:ADDRess", cIpAddr, kQry},
    {"SYSTem:REMote", cRemote, kSet},
    {"SYSTem:LOCal", cRemote, kSet},
    {"SYSTem:RWLock", cRemote, kSet},
    {"SYSTem:RSENse[:STATe]", cSense, kSet | kQry | kArg},
    {"SYSTem:PRESet", cRst, kSet},
    {"OUTPut[:STATe]", cOut, kSet | kQry | kArg},
    {"OUTPut:DISCharge[:STATe]", cDischarge, kSet | kQry | kArg},
    {"[SOURce]:VOLTage[:LEVel][:IMMediate][:AMPLitude]", cVolt, kSet | kQry | kArg},
    {"[SOURce]:CURRent[:LEVel][:IMMediate][:AMPLitude]", cCurr, kSet | kQry | kArg},
    {"[SOURce]:CURRent:LIMit[:AMPLitude]", cCurr, kSet | kQry | kArg},
    {"[SOURce]:VOLTage:PROTection[:LEVel]", cOvp, kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe[:UPPer]", cRange, kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe:AUTO", cRangeAuto, kSet | kQry | kArg},
    {"[SENSe]:APERture", cAper, kSet | kQry | kArg},
    {"MEASure[:SCALar][:ALL]", cMeas, kQry},
    {"MEASure[:SCALar]:VOLTage[:DC]", cMeasV, kQry},
    {"MEASure[:SCALar]:CURRent[:DC]", cMeasI, kQry},
    {"MEASure[:SCALar]:POWer[:DC]", cMeasP, kQry},
    {"READ[:ALL]", cMeas, kQry},
    {"ACQuire[:STATe]", cAcq, kSet | kQry | kArg},
    {"ACQuire:SRATe", cAcqRate, kQry},
    {"ACQuire:PORT", cAcqPort, kQry},
    {"STATus:OPERation[:EVENt]", cOperEv, kQry},
    {"STATus:OPERation:CONDition", cOperCond, kQry},
    {"STATus:OPERation:ENABle", cOperEn, kSet | kQry | kArg},
    {"STATus:QUEStionable[:EVENt]", cQuesEv, kQry},
    {"STATus:QUEStionable:CONDition", cQuesCond, kQry},
    {"STATus:QUEStionable:ENABle", cQuesEn, kSet | kQry | kArg},
    {"STATus:PRESet", cPreset, kSet},
};

struct ErrText {
    int16_t     code;
    const char *text;
};
PA_COLD_DATA const ErrText kErrText[] = {
    {0, "No error"},
    {-102, "Syntax error"},
    {-104, "Data type error"},
    {-108, "Parameter not allowed"},
    {-109, "Missing parameter"},
    {-113, "Undefined header"},
    {-131, "Invalid suffix"},
    {-200, "Execution error"},
    {-221, "Settings conflict"},
    {-222, "Data out of range"},
    {-224, "Illegal parameter value"},
    {-230, "Data corrupt or stale"},
    {-350, "Queue overflow"},
    {-363, "Input buffer overrun"},
    {-410, "Query INTERRUPTED"},
    {-430, "Query DEADLOCKED"},
};

inline char up(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
inline bool  space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

PA_COLD bool word(const char *a, const char *b)   /* b in capitals */
{
    while (*a && up(*a) == *b) {
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* ---------------------------------------------------------------- headers */

struct Node {
    const char *s;
    uint8_t     n;
    bool        opt;
};

PA_HOT uint8_t split(const char *p, Node *v, uint8_t max)
{
    uint8_t k = 0u;
    bool    opt = false;
    while (*p && k < max) {
        if (*p == '[' || *p == ']' || *p == ':') {
            opt = *p == '[' ? true : *p == ']' ? false : opt;
            p++;
            continue;
        }
        v[k].s   = p;
        v[k].opt = opt;
        while (*p && *p != ':' && *p != '[' && *p != ']') {
            p++;
        }
        v[k].n = (uint8_t)(p - v[k].s);
        k++;
    }
    return *p ? (uint8_t)0xFFu : k;
}

PA_HOT bool node(const Node &pat, const Node &h)   /* short or long form, a trailing 1 allowed */
{
    uint8_t sh = 0u;
    while (sh < pat.n && !(pat.s[sh] >= 'a' && pat.s[sh] <= 'z')) {
        sh++;
    }
    const uint8_t n = h.n > 1u && h.s[h.n - 1u] == '1' ? (uint8_t)(h.n - 1u) : h.n;
    if (n != sh && n != pat.n) {
        return false;
    }
    for (uint8_t i = 0; i < n; i++) {
        if (up(h.s[i]) != up(pat.s[i])) {
            return false;
        }
    }
    return true;
}

PA_HOT bool match(const Node *p, uint8_t pn, const Node *h, uint8_t hn)
{
    for (;;) {
        if (pn == 0u) {
            return hn == 0u;
        }
        if (p->opt && match(p + 1, (uint8_t)(pn - 1u), h, hn)) {
            return true;
        }
        if (hn == 0u || !node(*p, *h)) {
            return false;
        }
        p++;
        h++;
        pn--;
        hn--;
    }
}

PA_HOT const Cmd *find(const char *hdr)
{
    Node h[6], p[6];
    const uint8_t hn = split(hdr, h, 6u);
    if (hn == 0u || hn == 0xFFu) {
        return nullptr;
    }
    const char first = up(*h[0].s);
    for (const Cmd &c : kCmds) {
        if (first != c.pat[c.pat[0] == '[' ? 1 : 0] && (c.pat[0] != '[' || first != strchr(c.pat, ']')[2])) {
            continue;   /* most of the table ends here */
        }
        const uint8_t pn = split(c.pat, p, 6u);
        if (match(p, pn, h, hn)) {
            return &c;
        }
    }
    return nullptr;
}

/* ---------------------------------------------------------------- values */

/* A number with its unit ('V', 'A', 'S'; 0 = none) in millionths. 0 = fine, else the error. */
PA_COLD int16_t number(const char *s, char unit, uint32_t &out)
{
    bool     neg = false, dot = false, any = false;
    uint32_t m = 0u;
    int32_t  e = unit ? 6 : 0;
    if (*s == '+' || *s == '-') {
        neg = *s++ == '-';
    }
    for (; (*s >= '0' && *s <= '9') || (*s == '.' && !dot); s++) {
        if (*s == '.') {
            dot = true;
            continue;
        }
        any = true;
        if (m < 100000000u) {
            m = m * 10u + (uint32_t)(*s - '0');
            e -= dot ? 1 : 0;
        } else {
            e += dot ? 0 : 1;
        }
    }
    if (!any) {
        return -104;
    }
    if (up(*s) == 'E' && ((s[1] >= '0' && s[1] <= '9') || ((s[1] == '-' || s[1] == '+') && s[2] >= '0' && s[2] <= '9'))) {
        s++;
        const bool en = *s == '-';
        if (*s == '-' || *s == '+') {
            s++;
        }
        int32_t x = 0;
        for (; *s >= '0' && *s <= '9'; s++) {
            x = x < 100 ? x * 10 + (*s - '0') : x;
        }
        e += en ? -x : x;
    }
    while (space(*s)) {
        s++;
    }
    if (*s) {
        if (unit == 0) {
            return -131;
        }
        const char c = up(*s);
        if (c == 'M' || c == 'U' || c == 'N' || c == 'K') {
            e += c == 'M' ? -3 : c == 'U' ? -6 : c == 'N' ? -9 : 3;
            s++;
        }
        if (up(*s) != unit || s[1] != '\0') {
            return -131;
        }
    }
    for (; e > 0 && m; e--) {
        if (m > 0xFFFFFFFFu / 10u) {
            return -222;
        }
        m *= 10u;
    }
    for (; e < 0 && m; e++) {
        m = e == -1 ? (m + 5u) / 10u : m / 10u;
    }
    if (neg && m) {
        return -222;
    }
    out = m;
    return 0;
}

PA_COLD int16_t value(const char *s, char unit, uint32_t lo, uint32_t hi, uint32_t def, uint32_t &out)
{
    if (word(s, "MIN") || word(s, "MINIMUM")) {
        out = lo;
    } else if (word(s, "MAX") || word(s, "MAXIMUM")) {
        out = hi;
    } else if (word(s, "DEF") || word(s, "DEFAULT")) {
        out = def;
    } else {
        const int16_t e = number(s, unit, out);
        if (e) {
            return e;
        }
        if (out < lo || out > hi) {
            return -222;
        }
    }
    return 0;
}

PA_COLD int16_t boolean(const char *s, bool &on)
{
    if (word(s, "ON") || word(s, "OFF")) {
        on = up(s[1]) == 'N';
        return 0;
    }
    uint32_t v;
    const int16_t e = number(s, 0, v);
    on = v != 0u;
    return e;
}

/* ---------------------------------------------------------------- answers */

PA_COLD void put(Session &s, const char *t)
{
    if (s.outN && s.outN < CFG_SCPI_OUT - 2u) {
        s.out[s.outN++] = ';';
    }
    while (*t && s.outN < CFG_SCPI_OUT - 2u) {   /* room for the newline */
        s.out[s.outN++] = *t++;
    }
}
PA_COLD void putU(Session &s, uint32_t v)
{
    char b[12];
    Fmt::format(b, sizeof(b), "%lu", (unsigned long)v);
    put(s, b);
}
/* mag / 10^dec */
PA_COLD char *dec(char *b, size_t n, bool neg, uint32_t mag, uint8_t digits)
{
    uint32_t p = 1u;
    for (uint8_t i = 0; i < digits; i++) {
        p *= 10u;
    }
    Fmt::format(b, n, "%s%lu.%0*lu", neg && mag ? "-" : "", (unsigned long)(mag / p), (int)digits, (unsigned long)(mag % p));
    return b;
}
PA_COLD void putMicro(Session &s, uint32_t v)
{
    char b[20];
    put(s, dec(b, sizeof(b), false, v, 6u));
}

uint32_t mag64(int64_t v)
{
    const uint64_t a = (uint64_t)(v < 0 ? -v : v);
    return a > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)a;
}

PA_COLD void putMeas(Session &s, uint8_t what, const ScpiDev::Meas &m)
{
    char    b[64];
    size_t  n = 0u;
    if (what & 1u) {
        dec(b, sizeof(b), m.uv < 0, (uint32_t)(m.uv < 0 ? -m.uv : m.uv), 6u);
        n = strlen(b);
    }
    if (what & 2u) {
        if (n) {
            b[n++] = ',';
        }
        if (m.over) {
            strcpy(b + n, "9.9E+37");   /* SCPI: over range */
        } else {
            dec(b + n, sizeof(b) - n, m.na < 0, mag64(m.na), 9u);
        }
        n = strlen(b);
    }
    if (what & 4u) {
        if (n) {
            b[n++] = ',';
        }
        const int64_t fw = (int64_t)m.uv * m.na;   /* 1e-15 W */
        if (m.over) {
            strcpy(b + n, "9.9E+37");
        } else if (mag64(fw / 1000000) < 4000000000u) {
            dec(b + n, sizeof(b) - n, fw < 0, mag64(fw / 1000000), 9u);
        } else {
            dec(b + n, sizeof(b) - n, fw < 0, mag64(fw / 1000000000), 6u);
        }
    }
    put(s, b);
}

PA_COLD void errText(char *b, size_t n, const Scpi::Err &e)
{
    const char *t = "Error";
    for (const ErrText &x : kErrText) {
        if (x.code == e.code) {
            t = x.text;
        }
    }
    Fmt::format(b, n, "%d,\"%s%s%s\"", (int)e.code, t, e.why ? "; " : "", e.why ? e.why : "");
}

PA_COLD Scpi::Err popErr(Session &s)
{
    Scpi::Err e = {0, nullptr};
    if (s.errN) {
        e = s.err[0];
        s.errN--;
        for (uint8_t i = 0; i < s.errN; i++) {
            s.err[i] = s.err[i + 1u];
        }
    }
    return e;
}

/* ---------------------------------------------------------------- status */

uint16_t operCond()
{
    return (uint16_t)((ScpiDev::out() == ScpiDev::Out::On ? (uint32_t)kOperOn : 0u) |
                      (ScpiDev::acqOn() ? (uint32_t)kOperAcq : 0u));
}

void latch(Session &s)
{
    const uint16_t o = operCond(), q = ScpiDev::questionable();
    s.operEv  = (uint16_t)(s.operEv | (o & ~s.operWas));
    s.quesEv  = (uint16_t)(s.quesEv | (q & ~s.quesWas));
    s.operWas = o;
    s.quesWas = q;
}

/* ---------------------------------------------------------------- one command */

PA_COLD void result(Session &s, const char *why)
{
    if (why) {
        Scpi::error(s, -221, why);
    }
}

constexpr uint32_t kRangeMaxUa[4] = {0u, CFG_SCPI_RANGE_LOW_UA, CFG_SCPI_RANGE_MID_UA, CFG_ISET_MAX_MA * 1000u};

PA_COLD void run(Session &s, const Cmd &c, bool q, char *arg)
{
    int16_t  e  = 0;
    uint32_t v  = 0u;
    bool     on = false;
    char     b[CFG_SCPI_TEXT];
    switch (c.id) {
    case cIdn:
        ScpiDev::idn(b, sizeof(b));
        put(s, b);
        break;
    case cRst:
        ScpiDev::reset();
        s.aperUs = CFG_SCPI_APER_US;
        s.opc    = false;
        break;
    case cCls:
        s.errN = 0u;
        s.esr = 0u;
        s.operEv = s.quesEv = 0u;
        s.opc = false;
        break;
    case cEse:
    case cSre:
    case cOperEn:
    case cQuesEn: {
        const bool wide = c.id == cOperEn || c.id == cQuesEn;
        uint16_t  &r16  = c.id == cOperEn ? s.operEn : s.quesEn;
        uint8_t   &r8   = c.id == cEse ? s.ese : s.sre;
        if (q) {
            putU(s, wide ? r16 : r8);
        } else if ((e = value(arg, 0, 0u, wide ? 32767u : 255u, 0u, v)) == 0) {
            if (wide) {
                r16 = (uint16_t)v;
            } else {
                r8 = (uint8_t)(c.id == cSre ? v & ~64u : v);
            }
        }
        break;
    }
    case cEsr:
        putU(s, s.esr);
        s.esr = 0u;
        break;
    case cStb:
        putU(s, Scpi::stb(s, s.outN != 0u));
        break;
    case cOpc:
        if (q) {
            s.wait = Wait::Opc;
        } else {
            s.opc = true;
        }
        break;
    case cWai:
        s.wait = Wait::Wai;
        break;
    case cTst:
        put(s, "0");
        break;
    case cTrg:
    case cRemote:
        break;
    case cErr: {
        const Scpi::Err x = popErr(s);
        errText(b, sizeof(b), x);
        put(s, b);
        break;
    }
    case cErrCount:
        putU(s, s.errN);
        break;
    case cErrAll: {
        uint16_t from = 0u;
        do {
            const Scpi::Err x = popErr(s);
            errText(b, sizeof(b), x);
            put(s, b);
            if (from) {
                s.out[from] = ',';   /* one answer, a list */
            }
            from = s.outN;
        } while (s.errN);
        break;
    }
    case cVers:
        put(s, "1999.0");
        break;
    case cFault: {
        const char *name = nullptr;
        bool        any  = false;
        for (uint8_t i = 0; const uint8_t code = ScpiDev::fault(i, name); i++) {
            Fmt::format(b, sizeof(b), "%u,\"%s\"", (unsigned)code, name);
            const uint16_t at = s.outN;
            put(s, b);
            if (any) {
                s.out[at] = ',';
            }
            any = true;
        }
        if (!any) {
            put(s, "0,\"No fault\"");
        }
        break;
    }
    case cFaultClear:
        ScpiDev::clearFaults();
        break;
    case cHard: {
        uint32_t       vin = 0u, pump = 0u;
        const uint32_t bits = ScpiDev::hardware(vin, pump);
        Fmt::format(b, sizeof(b), "%lu,%lu,%lu", (unsigned long)bits, (unsigned long)vin, (unsigned long)pump);
        put(s, b);
        break;
    }
    case cPanel: {
        int32_t v[7] = {0, 0, 0, 0, 0, 0, 0};
        ScpiDev::panel(v);
        Fmt::format(b, sizeof(b), "%ld,%ld,%ld,%ld,%ld,%ld,%ld", (long)v[0], (long)v[1], (long)v[2], (long)v[3], (long)v[4],
                    (long)v[5], (long)v[6]);
        put(s, b);
        break;
    }
    case cIpAddr: {
        const uint32_t ip = Net::ip();
        Fmt::format(b, sizeof(b), "\"%u.%u.%u.%u\"", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255u),
                    (unsigned)(ip >> 8 & 255u), (unsigned)(ip & 255u));
        put(s, b);
        break;
    }
    case cPreset:
        s.operEn = s.quesEn = 0u;
        break;
    case cOut:
        if (q) {
            put(s, ScpiDev::out() == ScpiDev::Out::On ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            if (const char *why = ScpiDev::output(on)) {
                Scpi::error(s, -221, why);
            } else if (on) {
                s.wait = Wait::OutOn;
            }
        }
        break;
    case cDischarge:
        if (q) {
            put(s, ScpiDev::discharging() ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::discharge(on));
        }
        break;
    case cVolt:
    case cCurr:
    case cOvp: {
        const uint32_t lo = c.id == cOvp ? CFG_OVP_LIMIT_MIN_MV * 1000u : 0u;
        const uint32_t hi = c.id == cVolt   ? CFG_VOUT_MAX_MV * 1000u
                            : c.id == cCurr ? CFG_ISET_MAX_MA * 1000u
                                            : CFG_OVP_LIMIT_MAX_MV * 1000u;
        const char     u  = c.id == cCurr ? 'A' : 'V';
        if (q) {
            v = c.id == cVolt ? ScpiDev::volt() : c.id == cCurr ? ScpiDev::curr() : ScpiDev::ovp();
            if (*arg) {
                e = value(arg, u, lo, hi, lo, v);
            }
            if (e == 0) {
                putMicro(s, v);
            }
        } else if ((e = value(arg, u, lo, hi, lo, v)) == 0) {
            result(s, c.id == cVolt ? ScpiDev::setVolt(v) : c.id == cCurr ? ScpiDev::setCurr(v) : ScpiDev::setOvp(v));
        }
        break;
    }
    case cSense:
        if (q) {
            put(s, ScpiDev::sense() ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::setSense(on));
        }
        break;
    case cRange:
        if (q) {
            putMicro(s, kRangeMaxUa[ScpiDev::rangeNow() & 3u]);
        } else if ((e = value(arg, 'A', 0u, kRangeMaxUa[3], kRangeMaxUa[3], v)) == 0) {
            result(s, ScpiDev::setRange(v <= kRangeMaxUa[1] ? 1u : v <= kRangeMaxUa[2] ? 2u : 3u));
        }
        break;
    case cRangeAuto:
        if (q) {
            put(s, ScpiDev::rangeSet() == 0u ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::setRange(on ? 0u : ScpiDev::rangeNow()));
        }
        break;
    case cAper:
        if (q) {
            putMicro(s, s.aperUs);
        } else if ((e = value(arg, 'S', CFG_SCPI_APER_MIN_US, CFG_SCPI_APER_MAX_US, CFG_SCPI_APER_US, v)) == 0) {
            s.aperUs = v;
        }
        break;
    case cMeas:
    case cMeasV:
    case cMeasI:
    case cMeasP:
        s.what = c.id == cMeas ? 7u : c.id == cMeasV ? 1u : c.id == cMeasI ? 2u : 4u;
        s.wait = Wait::MeasStart;
        break;
    case cAcq:
        if (q) {
            put(s, ScpiDev::acqOn() ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::acq(on));
        }
        break;
    case cAcqRate:
        putU(s, CFG_ACQ_SPS / 2u);
        break;
    case cAcqPort:
        putU(s, CFG_ETH_PORT_STREAM);
        break;
    case cOperEv:
        putU(s, s.operEv);
        s.operEv = 0u;
        break;
    case cOperCond:
        putU(s, operCond());
        break;
    case cQuesEv:
        putU(s, s.quesEv);
        s.quesEv = 0u;
        break;
    case cQuesCond:
        putU(s, ScpiDev::questionable());
        break;
    }
    if (e) {
        Scpi::error(s, e);
    }
}

/* Runs one unit: "HEADer[?] [value]", already cut out of the line. */
PA_COLD void unit(Session &s, char *u)
{
    while (space(*u)) {
        u++;
    }
    if (*u == '\0') {
        return;
    }
    char *a = u;
    while (*a && !space(*a)) {
        a++;
    }
    char *he = a;
    while (space(*a)) {
        a++;
    }
    for (char *e = a + strlen(a); e > a && space(e[-1]);) {
        *--e = '\0';
    }
    const bool q = he[-1] == '?';
    if (q) {
        he--;
    }
    *he = '\0';

    const Cmd *c = nullptr;
    if (*u == '*') {
        c = find(u);
    } else {
        char full[CFG_SCPI_TEXT];
        if (*u != ':' && s.path[0] != '\0') {   /* SCPI: the path of the unit before */
            Fmt::format(full, sizeof(full), "%s:%s", s.path, u);
            c = find(full);
        }
        if (!c) {
            Fmt::format(full, sizeof(full), "%s", *u == ':' ? u + 1 : u);
            c = find(full);
        }
        if (c) {
            char *cut = strrchr(full, ':');
            const size_t n = cut ? (size_t)(cut - full) : 0u;
            if (n < sizeof(s.path)) {
                memcpy(s.path, full, n);
                s.path[n] = '\0';
            }
        }
    }
    if (!c || !(c->f & (q ? kQry : kSet))) {
        Scpi::error(s, -113);
    } else if (!q && (c->f & kArg) && *a == '\0') {
        Scpi::error(s, -109);
    } else if (*a && !(c->f & kArg)) {
        Scpi::error(s, -108);
    } else {
        run(s, *c, q, a);
    }
}

/* What a held session waits for. true = go on. */
PA_COLD bool waited(Session &s)
{
    ScpiDev::Meas m;
    bool          ok = false;
    switch (s.wait) {
    case Wait::None:
        return true;
    case Wait::Opc:
    case Wait::Wai:
        if (!ScpiDev::settled()) {
            return false;
        }
        if (s.wait == Wait::Opc) {
            put(s, "1");
        }
        break;
    case Wait::OutOn:
        if (ScpiDev::out() == ScpiDev::Out::Starting) {
            return false;
        }
        if (const char *why = ScpiDev::outWhy()) {
            Scpi::error(s, -200, why);
        }
        break;
    case Wait::MeasStart:
        if (ScpiDev::measStart(s.aperUs)) {
            s.wait = Wait::Meas;
        }
        return false;
    case Wait::Meas:
        if (!ScpiDev::measDone(ok, m)) {
            return false;
        }
        if (ok) {
            putMeas(s, s.what, m);
        } else {
            Scpi::error(s, -230, "no readings");
            put(s, "9.91E+37");   /* SCPI: not a number, so the reader is not left waiting */
        }
        break;
    }
    s.wait = Wait::None;
    return true;
}

PA_COLD void step(Session &s)
{
    if (!waited(s)) {
        return;
    }
    char *u = s.next, *p = u;
    char  quote = 0;
    for (; *p && (quote || *p != ';'); p++) {
        if (quote ? *p == quote : (*p == '"' || *p == '\'')) {
            quote = quote ? (char)0 : *p;
        }
    }
    const bool last = *p == '\0';
    *p = '\0';
    if (!last || *u) {
        unit(s, u);
    }
    if (!last) {
        s.next = p + 1;
        return;
    }
    if (s.wait != Wait::None) {
        s.next = p;   /* empty rest: ends the line once the wait is over */
        return;
    }
    s.next = nullptr;
    s.inN  = 0u;
    if (s.outN) {
        s.out[s.outN++] = '\n';
        s.ready         = true;
    }
}

}  // namespace

namespace Scpi {

PA_COLD void reset(Session &s)
{
    memset((void *)&s, 0, sizeof(s));
    s.esr     = kPon;
    s.aperUs  = CFG_SCPI_APER_US;
    s.operWas = operCond();
    s.quesWas = ScpiDev::questionable();
}

PA_COLD void clear(Session &s)
{
    s.next = nullptr;
    s.inN = s.outN = 0u;
    s.over = s.ready = s.opc = false;
    s.wait = Wait::None;
}

PA_COLD void error(Session &s, int16_t code, const char *why)
{
    s.esr = (uint8_t)(s.esr | (code <= -400 ? kQye : code <= -300 ? kDde : code <= -200 ? kExe : kCme));
    if (s.errN < CFG_SCPI_ERRORS) {
        s.err[s.errN++] = {code, why};
    } else {
        s.err[CFG_SCPI_ERRORS - 1u] = {-350, nullptr};
    }
}

uint32_t feed(Session &s, const uint8_t *d, uint32_t n, bool end)
{
    if (busy(s)) {
        return 0u;
    }
    uint32_t i = 0u;
    bool     line = false;
    while (i < n && !line) {
        const char c = (char)d[i++];
        if (c == '\n') {
            line = true;
        } else if (s.inN < CFG_SCPI_LINE - 1u) {
            s.in[s.inN++] = c;
        } else {
            s.over = true;
        }
    }
    if (!line && !(end && i == n)) {
        return i;
    }
    s.in[s.inN] = '\0';
    if (s.over) {
        s.over = false;
        s.inN  = 0u;
        error(s, -363);
    } else if (s.inN) {
        s.next    = s.in;
        s.path[0] = '\0';
    }
    return i;
}

bool busy(const Session &s) { return s.next != nullptr || s.ready; }

void task(Session &s)
{
    latch(s);
    if (s.opc && ScpiDev::settled()) {
        s.opc = false;
        s.esr |= kOpcBit;
    }
    if (s.next && !s.ready) {
        step(s);
    }
}

void taken(Session &s)
{
    s.ready = false;
    s.outN  = 0u;
}

uint8_t stb(Session &s, bool mav)
{
    uint8_t b = (uint8_t)((s.errN ? 4u : 0u) | ((s.quesEv & s.quesEn) ? 8u : 0u) | (mav ? 16u : 0u) |
                          ((s.esr & s.ese) ? 32u : 0u) | ((s.operEv & s.operEn) ? 128u : 0u));
    return (uint8_t)(b | ((b & s.sre) ? 64u : 0u));
}

}  // namespace Scpi
