#include "net/ScpiCal.h"

#include <string.h>

#include "board/Cal.h"
#include "board/CalGuide.h"
#include "board/Store.h"
#include "board_config.h"
#include "pa_cold.h"
#include "system/Fmt.h"
#include "system/Hal.h"

namespace {

using Scpi::Session;
using namespace ScpiUse;

enum : uint8_t { kStart, kNext, kTake, kValue, kSkip, kBack, kPoint, kApply, kSave, kAbort, kState, kData };
PA_COLD_DATA constexpr char kWhat[]  = "STARt,NEXT,TAKE,VALue,SKIP,BACK,POINt,APPLy,SAVE,ABORt,STATe,DATA";
PA_COLD_DATA constexpr char kPart[]  = "VOLT,FINE,ZERO,LOW,MID,HIGH,LIM,NONE";
PA_COLD_DATA constexpr char kSet[]   = "FEW,MANY,CHECk";
PA_COLD_DATA constexpr char kState_[] = "IDLE,WIRE,MOVE,SET,TEST,READ,RUN,DONE,SAVE";
PA_COLD_DATA constexpr char kNote[]  = "NONE,OFF,ON,SHORT,LOADON,NOLOAD,STRONG,WEAK,OPEN,MOVED,APPLIED,SAVED,RESTORED,ABORTED,LOST,TURNEDOFF,NOTSETTLED,SAVEFAILED";

struct Out {
    Session &s;
    uint16_t from;
    char     b[24];
};
PA_COLD void word(Out &o, uint8_t k, const char *list)
{
    choiceName(o.b, k, list);
    more(o.s, o.from, o.b);
}
PA_COLD void num(Out &o, int64_t v, uint8_t digits)   /* digits: behind the point of |v| < 2^32 */
{
    const bool     neg = v < 0;
    const uint64_t m   = (uint64_t)(neg ? -v : v);
    if (digits == 0u) {
        Fmt::format(o.b, sizeof(o.b), "%lu", (unsigned long)m);
    } else {
        dec(o.b, sizeof(o.b), neg, m > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)m, digits);
    }
    more(o.s, o.from, o.b);
}

PA_COLD void state(Out &o)
{
    CalGuide::Now n;
    CalGuide::now(n);
    const bool big = n.part >= CalGuide::High;
    word(o, (uint8_t)n.st, kState_);
    word(o, n.st == CalGuide::St::Idle ? (uint8_t)CalGuide::kParts : (uint8_t)n.part, kPart);
    num(o, n.k, 0u);
    num(o, n.n, 0u);
    num(o, n.out, 0u);
    num(o, n.setMv, 3u);
    num(o, n.ask, big ? 6u : 9u);
    num(o, n.uv, 6u);
    num(o, n.na, 9u);
    num(o, n.left, 0u);
    num(o, n.still, 0u);
    num(o, Cal::unsaved() ? 1 : 0, 0u);
    word(o, (uint8_t)n.note, kNote);
}

PA_COLD void point(Out &o, const CalGuide::Point &p)
{
    const uint8_t d = p.ask == 0u || p.ua ? 6u : 9u;
    num(o, p.st, 0u);
    num(o, p.setMv, 3u);
    num(o, p.ask, d);
    num(o, p.m, d);
    num(o, p.mUv, 6u);
    num(o, p.was, d);
    num(o, p.is, d);
}

PA_COLD char *uid(char *b, size_t n)
{
    uint32_t u[3];
    Hal::uid(u);
    Fmt::format(b, n, "%08lX%08lX", (unsigned long)u[1], (unsigned long)u[0]);
    return b;
}

PA_COLD uint32_t bytes()
{
    uint32_t n = 0u;
    while (Cal::image(n) != nullptr) {
        n++;
    }
    return n;
}

PA_COLD int16_t dataOut(Out &o, uint32_t n)
{
    const uint32_t all = bytes(), blocks = (all + CFG_CGUIDE_BLOCK - 1u) / CFG_CGUIDE_BLOCK;
    char           b[20];
    if (n == 0u) {
        more(o.s, o.from, "\"PACAL1\"");
        more(o.s, o.from, uid(b, sizeof(b)));
        num(o, blocks, 0u);
        num(o, all, 0u);
        Fmt::format(b, sizeof(b), "%08lX", (unsigned long)Cal::imageCrc());
        more(o.s, o.from, b);
        return 0;
    }
    if (n > blocks) {
        return -222;
    }
    more(o.s, o.from, "\"");
    char *d = o.s.out + o.s.outN;
    for (uint32_t at = (n - 1u) * CFG_CGUIDE_BLOCK; at < n * CFG_CGUIDE_BLOCK && at < all && o.s.outN + 5u < CFG_SCPI_OUT; at++) {
        const uint8_t v = *Cal::image(at);
        *d++ = "0123456789ABCDEF"[v >> 4];
        *d++ = "0123456789ABCDEF"[v & 15u];
        o.s.outN = (uint16_t)(o.s.outN + 2u);
    }
    *d = '"';
    o.s.outN++;
    return 0;
}

PA_COLD uint32_t hex(const char *p)
{
    uint32_t v = 0u;
    for (; *p != '\0'; p++) {
        v = v << 4 | (uint32_t)((*p <= '9' ? *p : *p + 9) & 15);
    }
    return v;
}

/* A signed value in millionths (V) or billionths (A). digit: one of its last digit */
PA_COLD int16_t signedOf(const char *a, char unit, int32_t exp, int64_t &v, int32_t &digit)
{
    const bool neg = *a == '-';
    a += neg || *a == '+' ? 1 : 0;
    uint32_t      m = 0u;
    const int16_t e = number(a, unit, m, exp);
    v               = neg ? -(int64_t)m : (int64_t)m;
    digit           = 1000000;
    bool dot = false;
    for (; (*a >= '0' && *a <= '9') || *a == '.'; a++) {
        digit = dot ? digit / 10 : digit;
        dot   = dot || *a == '.';
    }
    digit = *a != '\0' ? 0 : digit;   /* with an exponent: a meter on a cable, it gives all it has */
    return e;
}

PA_COLD int16_t run(Session &s, uint8_t what, bool q, char *p)
{
    Out         o    = {s, s.outN, {}};
    const char *no   = nullptr;
    const char *a    = item(p), *b = item(p), *c = item(p), *d = item(p);
    uint32_t    n    = 0u;
    const bool  args = what == kStart || what == kValue || what == kPoint || what == kData;
    if (*p != '\0' || (!args && *a != '\0')) {
        return -108;
    }
    if (args && *a == '\0') {
        return -109;
    }
    if (q != (what == kState || what == kPoint || (what == kData && *b == '\0'))) {
        return -113;
    }
    if (what == kPoint || what == kData) {
        if (const int16_t e = number(a, 0, n, 0)) {
            return e;
        }
    }
    switch (what) {
    case kStart: {
        const uint8_t part = choice(a, kPart), set = choice(b, kSet);
        uint32_t      r = 0u, w = 0u;
        if (part >= CalGuide::kParts || set > 2u) {
            return -224;
        }
        int16_t e = *c != '\0' ? number(c, 'O', r, 3) : (int16_t)0;
        e         = e != 0 || *d == '\0' ? e : number(d, 'W', w, 3);
        if (e != 0 || ((*c != '\0') != (*d != '\0'))) {
            return e != 0 ? e : (int16_t)-109;
        }
        if (part >= CalGuide::Low && (*c == '\0' || w == 0u || (r != 0u && r < 100u))) {
            return *c == '\0' ? -109 : -222;
        }
        no = CalGuide::start((CalGuide::Part)part, (CalGuide::Set)set, r, w);
        break;
    }
    case kNext: no = CalGuide::next(); break;
    case kTake: no = CalGuide::take(); break;
    case kValue: {
        CalGuide::Now now;
        CalGuide::now(now);
        const bool volts = now.part < CalGuide::Low;
        int64_t    m = 0, v = 0;
        int32_t    dm = 0, dv = 0;
        int16_t    e = signedOf(a, volts ? 'V' : 'A', volts ? 6 : 9, m, dm);
        if (e == -222) {
            no = "a thousand times off";   /* 4,294 V or 4.29 A at the most */
            break;
        }
        e = e != 0 || *b == '\0' ? e : signedOf(b, 'V', 6, v, dv);
        if (e != 0 && e != -222) {
            return e;
        }
        no = *c != '\0' ? "one value too many" : CalGuide::value(m, v > INT32_MAX || e != 0 ? INT32_MAX : (int32_t)v, *b != '\0', dm);
        break;
    }
    case kSkip: no = CalGuide::skip(); break;
    case kBack: no = CalGuide::back(); break;
    case kPoint: {
        CalGuide::Point t;
        if (n > 255u || !CalGuide::point((uint8_t)n, t)) {
            return -222;
        }
        point(o, t);
        break;
    }
    case kApply: no = CalGuide::apply(); break;
    case kSave: no = ScpiDev::calGuideSave(); break;
    case kAbort: CalGuide::abort(); break;
    case kState: state(o); break;
    default: {
        if (q) {
            return dataOut(o, n);
        }
        if (n != 0u) {
            no = n < 256u ? CalGuide::dataIn((uint16_t)n, b) : "order";
            break;
        }
        char u[20];
        uint32_t all = 0u;
        if (const int16_t e = number(c, 0, all, 0)) {
            return e;
        }
        no = strcmp(b, uid(u, sizeof(u))) != 0 ? "another unit" : CalGuide::dataEnd(all, hex(d));
        if (no != nullptr) {
            CalGuide::abort();
        }
        break;
    }
    }
    if (no != nullptr) {
        Scpi::error(s, -221, no);
    }
    return 0;
}

}  // namespace

PA_COLD bool ScpiCal::unit(Session &s, const char *hdr, bool q, char *arg)
{
    static PA_COLD_DATA const char *const kHead[2] = {"CALibration", "GUIDe"};
    hdr += *hdr == ':' ? 1 : 0;
    for (const char *h : kHead) {
        char    w[13];
        uint8_t n = 0u;
        while (*hdr != '\0' && *hdr != ':' && n < sizeof(w) - 1u) {
            w[n++] = *hdr++;
        }
        w[n] = '\0';
        if (choice(w, h) != 0u || *hdr++ != ':') {
            return false;
        }
    }
    const uint8_t what = choice(hdr, kWhat);
    const int16_t e    = what == 0xFFu ? (int16_t)-113 : run(s, what, q, arg);
    if (e != 0) {
        Scpi::error(s, e);
    }
    return true;
}
