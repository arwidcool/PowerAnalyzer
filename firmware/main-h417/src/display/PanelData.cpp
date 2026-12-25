#include "PanelData.h"

#include <string.h>

#include "PanelText.h"

#include "board_config.h"

namespace PanelData {

namespace {

constexpr uint16_t kFast = CFG_UI_TREND_N, kMid = CFG_UI_TREND_MID_N, kSlow = CFG_UI_TREND_SLOW_N;
constexpr uint8_t  kMidOf = 600u / kMid, kSlowOf = 6000u / kSlow;   // readings in one point
static_assert(kFast == 100u && kMidOf * kMid == 600u && kSlowOf * kSlow == 6000u, "10 s, 60 s and 10 minutes");

Point s_fast[kFast], s_mid[kMid], s_slow[kSlow];
struct Ring {
    Point   *p;
    uint16_t n;
    uint8_t  of;
    uint32_t made;                      // points ever made
    Sum      acc;                       // the point being made
    uint32_t event, stop;               // made at the trigger, made to stop at; stop 0 = no trigger
};
Ring             s_ring[kWindows] = {{s_fast, kFast, 1u, 0u, {}, 0u, 0u}, {s_mid, kMid, kMidOf, 0u, {}, 0u, 0u}, {s_slow, kSlow, kSlowOf, 0u, {}, 0u, 0u}};
Sum              s_run;

/* 16 bits: sign, 5-bit exponent, 10 bits (1 in 2048; the graph has 1 in 2784 at the most) */
constexpr uint16_t kNo = 0x7FFFu;
struct Fine {
    uint16_t x[6];                  // lowest and highest: current, voltage, power
};
Fine     s_fine[CFG_UI_FINE_N];
uint32_t s_fineN;                   // points finished
struct Now {                        // the point being made
    int64_t  x[6];
    uint16_t ms;
} s_now;

void fresh()
{
    s_now.ms = 0u;
    for (uint8_t k = 0; k < 6u; k++) {
        s_now.x[k] = (k & 1u) != 0u ? INT64_MIN : INT64_MAX;
    }
}

uint16_t small(int64_t x)
{
    if (x == INT64_MIN || x == INT64_MAX) {
        return kNo;
    }
    return x < 0 ? (uint16_t)(0x8000u | pack((uint64_t)-x, kFineBits)) : (uint16_t)pack((uint64_t)x, kFineBits);
}

Fine finePoint()
{
    Fine f;
    for (uint8_t k = 0; k < 6u; k++) {
        f.x[k] = small(s_now.x[k]);
    }
    return f;
}

/* ms of the same: into the point being made, and on into the next ones. 0 ms: it came within the ms of the last one */
void spread(uint32_t ms, const int64_t (&x)[3], bool volt, bool amp)
{
    do {
        const uint32_t room = CFG_UI_FINE_MS - s_now.ms, t = ms < room ? ms : room;
        for (uint8_t q = 0; q < 3u; q++) {
            if (q == kV ? volt : amp) {
                int64_t *const e = &s_now.x[2u * q];
                e[0]             = x[q] < e[0] ? x[q] : e[0];
                e[1]             = x[q] > e[1] ? x[q] : e[1];
            }
        }
        s_now.ms = (uint16_t)(s_now.ms + t);
        ms -= t;
        if (s_now.ms == CFG_UI_FINE_MS) {
            s_fine[s_fineN++ % CFG_UI_FINE_N] = finePoint();
            fresh();
        }
    } while (ms != 0u);
}

Point pointOf(const Sum &s)
{
    Point      p;
    const Stat i = s.stat(kI), w = s.stat(kP);
    p.v     = (uint32_t)PanelText::div64(s.v, s.n);
    p.vr[0] = (uint16_t)pack(p.v > s.vLo ? p.v - s.vLo : 0u, 11u);
    p.vr[1] = (uint16_t)pack(s.vHi > p.v ? s.vHi - p.v : 0u, 11u);
    const int64_t x[6] = {i.mean, i.lo, i.hi, w.mean, w.lo, w.hi};
    p.top = 0u;
    if (s.nI == 0u) {
        p.top = 1u << 30;
        return p;
    }
    for (uint8_t k = 0; k < 6u; k++) {
        const uint32_t q = pack((uint64_t)(x[k] < 0 ? -x[k] : x[k]), 15u);
        p.q[k]           = (uint16_t)q;
        p.top |= (q >> 16) << (4u * k) | (x[k] < 0 ? 1u << (24u + k) : 0u);
    }
    return p;
}

}  // namespace

uint32_t pack(uint64_t x, uint8_t bits)
{
    const uint32_t one = 1u << bits;
    uint8_t        e   = 0u;
    while ((x >> e) >= 2u * one) {
        e++;
    }
    x = e == 0u ? x : (x + ((uint64_t)1u << (e - 1u))) >> e;   /* rounded once */
    if (x >= 2u * one) {
        x >>= 1;
        e++;
    }
    return x < one ? (uint32_t)x : (((uint32_t)e + 1u) << bits) | ((uint32_t)x & (one - 1u));
}

uint64_t unpack(uint32_t x, uint8_t bits)
{
    const uint32_t e = x >> bits, one = 1u << bits;
    return e == 0u ? x : (uint64_t)((x & (one - 1u)) | one) << (e - 1u);
}

void Sum::clear()
{
    memset(this, 0, sizeof(*this));
    vLo = 0xFFFFFFFFu;
    iLo = pLo = INT64_MAX;
    iHi = pHi = INT64_MIN;
}

void Sum::add(const UiShare::Reading &r, bool amp)
{
    v += r.v[0];
    vLo = r.v[1] < vLo ? r.v[1] : vLo;
    vHi = r.v[2] > vHi ? r.v[2] : vHi;
    n++;
    if (!amp) {
        return;
    }
    i += r.i[0];
    p += r.p[0];
    iLo = r.i[1] < iLo ? r.i[1] : iLo;
    iHi = r.i[2] > iHi ? r.i[2] : iHi;
    pLo = r.p[1] < pLo ? r.p[1] : pLo;
    pHi = r.p[2] > pHi ? r.p[2] : pHi;
    nI++;
}

Stat Sum::stat(Q q) const
{
    if ((q == kV ? n : nI) == 0u) {
        return {kNone, kNone, kNone};
    }
    switch (q) {
    case kV: return {(int64_t)PanelText::div64(v * 1000u, n), (int64_t)vLo * 1000, (int64_t)vHi * 1000};
    case kI: return {PanelText::mean(i, nI), iLo, iHi};
    default: return {PanelText::mean(p, nI), pLo, pHi};
    }
}

void reset()
{
    for (Ring &r : s_ring) {
        r.made = r.stop = 0u;
        r.acc.clear();
    }
    s_run.clear();
    s_fineN = 0u;
    fresh();
}

void step(const UiShare::Ms &m)
{
    if (held(0u)) {
        return;   /* the trigger: the line stands still with its window */
    }
    const uint32_t uv  = (m.v & UiShare::kMsV) * 4u;
    const bool     amp = (m.v & UiShare::kMsNone) == 0u;
    int64_t        x[3];
    x[kI] = (m.v & UiShare::kMsBig) != 0u ? (int64_t)m.i * 1024 : m.i;
    x[kV] = (int64_t)uv * 1000;
    const int64_t f = ((int64_t)uv * x[kI]) >> 20;   /* uV x nA = 1e-6 nW; 1e6 = 2^20 / 1.048576 */
    x[kP]           = f + ((f * 3183) >> 16);
    spread(m.v >> UiShare::kMsShift, x, true, amp);
}

void gap(uint32_t ms)
{
    if (held(0u)) {
        return;
    }
    const int64_t none[3] = {0, 0, 0};
    spread(ms < CFG_UI_FINE_N * CFG_UI_FINE_MS ? ms : CFG_UI_FINE_N * CFG_UI_FINE_MS, none, false, false);
}

uint16_t fineHave()
{
    const uint32_t n = s_fineN < CFG_UI_FINE_N ? s_fineN : CFG_UI_FINE_N;
    return (uint16_t)(n + (s_now.ms != 0u ? 1u : 0u));
}

bool fine(uint16_t k, Q q, uint16_t &lo, uint16_t &hi)
{
    const uint16_t n = (uint16_t)(s_fineN < CFG_UI_FINE_N ? s_fineN : CFG_UI_FINE_N);
    if (k >= n) {
        lo = small(s_now.x[2u * q]);
        hi = small(s_now.x[2u * q + 1u]);
        return hi != kNo;
    }
    const Fine &f = s_fine[(s_fineN - n + k) % CFG_UI_FINE_N];
    lo = f.x[2u * q];
    hi = f.x[2u * q + 1u];
    return hi != kNo;
}

int64_t wide(uint16_t x)
{
    const int64_t v = (int64_t)unpack(x & 0x7FFFu, kFineBits);
    return x > 0x7FFFu ? -v : v;
}

uint32_t fineAgo(uint16_t k)
{
    const uint32_t n = s_fineN < CFG_UI_FINE_N ? s_fineN : CFG_UI_FINE_N;
    return k >= n ? s_now.ms / 2u : s_now.ms + (n - k) * CFG_UI_FINE_MS - CFG_UI_FINE_MS / 2u;
}

int64_t fineTop(Q q)
{
    const uint32_t n   = s_fineN < CFG_UI_FINE_N ? s_fineN : CFG_UI_FINE_N;
    uint16_t       top = 0u;
    for (uint32_t k = 0; k < n; k++) {   /* packed numbers over 0 are in order */
        const uint16_t x = s_fine[k].x[2u * q + 1u];
        top              = x < kNo && x > top ? x : top;
    }
    const int64_t a = (int64_t)unpack(top, kFineBits), b = s_now.x[2u * q + 1u];
    return b > a ? b : a;
}

void add(const UiShare::Reading &x, bool amp)
{
    for (Ring &r : s_ring) {
        if (r.stop != 0u && r.made >= r.stop) {
            continue;
        }
        r.acc.add(x, amp);
        if (r.acc.n >= r.of) {
            r.p[r.made++ % r.n] = pointOf(r.acc);
            r.acc.clear();
        }
    }
    s_run.add(x, amp);
}

void hold(uint8_t pre)
{
    for (Ring &r : s_ring) {
        const uint32_t after = r.n - (uint32_t)r.n * (pre < 100u ? pre : 100u) / 100u;
        r.event = r.made;                              /* the point being made has the event */
        r.stop  = r.made + (after != 0u ? after : 1u);
    }
}

void live()
{
    if (held(0u)) {
        s_fineN = 0u;
        fresh();
    }
    for (uint8_t w = 0; w < kWindows; w++) {
        if (held(w)) {
            s_ring[w].made = 0u;
            s_ring[w].acc.clear();
        }
        s_ring[w].stop = 0u;
    }
}

bool held(uint8_t win) { return s_ring[win].stop != 0u && s_ring[win].made >= s_ring[win].stop; }

int mark(uint8_t win)
{
    const Ring &r = s_ring[win];
    return r.stop == 0u || r.made == r.event ? -1 : (int)r.n - (int)(r.made - r.event);
}

uint16_t points(uint8_t win) { return s_ring[win].n; }

uint16_t have(uint8_t win)
{
    const Ring &r = s_ring[win];
    return (uint16_t)(r.made < r.n ? r.made : r.n);
}

uint32_t value(uint8_t win) { return s_ring[win].made; }

const Point &at(uint8_t win, uint16_t k)
{
    const Ring &r = s_ring[win];
    return r.p[(r.made - have(win) + k) % r.n];
}

int64_t nano(const Point &p, Q q, uint8_t which)
{
    if (q == kV) {
        const uint32_t d = which == 0u ? 0u : (uint32_t)unpack(p.vr[which - 1u], 11u);
        return (int64_t)(which == 1u ? (p.v > d ? p.v - d : 0u) : p.v + d) * 1000;
    }
    if (((p.top >> 30) & 1u) != 0u) {
        return kNone;
    }
    const uint8_t k = (uint8_t)(which + (q == kP ? 3u : 0u));
    const int64_t x = (int64_t)unpack(p.q[k] | (((p.top >> (4u * k)) & 15u) << 16), 15u);
    return ((p.top >> (24u + k)) & 1u) != 0u ? -x : x;
}

Stat stat(uint8_t time, Q q)
{
    if (time == 3u) {
        return s_run.stat(q);
    }
    const uint8_t win = time == 2u ? 1u : 0u;
    const Ring   &g   = s_ring[win];
    uint16_t      n   = have(win);
    if (time == 0u && n > 10u) {
        n = 10u;
    }
    Stat     r = {0, INT64_MAX, INT64_MIN};
    uint32_t w = 0u;
    for (uint32_t k = 1u; k <= n; k++) {
        const Point  &p  = g.p[(g.made - k) % g.n];
        const int64_t lo = nano(p, q, 1u), hi = nano(p, q, 2u);
        if (hi == kNone) {
            continue;
        }
        r.mean += nano(p, q, 0u) * g.of;
        r.lo = lo < r.lo ? lo : r.lo;
        r.hi = hi > r.hi ? hi : r.hi;
        w += g.of;
    }
    if ((q == kV ? g.acc.n : g.acc.nI) != 0u) {   /* the newest readings, not yet a point */
        const Stat a = g.acc.stat(q);
        r.mean += a.mean * (int64_t)(q == kV ? g.acc.n : g.acc.nI);
        r.lo = a.lo < r.lo ? a.lo : r.lo;
        r.hi = a.hi > r.hi ? a.hi : r.hi;
        w += q == kV ? g.acc.n : g.acc.nI;
    }
    if (w == 0u) {
        return {kNone, kNone, kNone};
    }
    r.mean = PanelText::mean(r.mean, w);
    return r;
}

}  // namespace PanelData
