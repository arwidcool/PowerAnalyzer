#include "PanelData.h"

#include <string.h>

#include "PanelText.h"

#include "board_config.h"
#include "div64.h"
#include "pa_cold.h"

namespace PanelData {

namespace {

constexpr uint16_t kFast = CFG_UI_TREND_N, kMid = CFG_UI_TREND_MID_N, kSlow = CFG_UI_TREND_SLOW_N;
constexpr uint8_t  kMidOf = 200u / kMid, kSlowOf = 6000u / kSlow;   // readings in one point
static_assert(kFast == 20u && kMidOf * kMid == 200u && kSlowOf * kSlow == 6000u, "2 s, 20 s and 10 minutes");

const uint32_t kSpanMs[kWindows]  = {200u, 2000u, 20000u, 600000u};
const uint16_t kPoints[kWindows]  = {2u, kFast, kMid, kSlow};   // readings' points in each window
constexpr uint32_t kPointMs = 100u;

struct Held {
    uint32_t event, stop;               // made at the trigger, made to stop at; stop 0 = runs
    bool     paused;                    // stopped by the user, not by the trigger
    bool     is(uint32_t made) const { return paused || (stop != 0u && made >= stop); }
};

Point s_fast[kFast], s_mid[kMid], s_slow[kSlow];
struct Ring {
    Point   *p;
    uint16_t n;
    uint8_t  of;
    uint32_t made;                      // points ever made
    Sum      acc;                       // the point being made
    Held     h;
};
Ring s_ring[3];   /* set up by reset() */
Sum  s_run;
Ring &ringOf(uint8_t win) { return s_ring[win < 2u ? 0u : win - 1u]; }
/* The two short windows take the newest readings of the same ring. Held: these readings stay theirs; 0 = none. */
uint32_t s_end[2];
uint32_t endOf(uint8_t win)
{
    const uint32_t made_ = ringOf(win).made;
    return win < 2u && s_end[win] != 0u && made_ >= s_end[win] ? s_end[win] : made_;
}

/* The points of the 1 ms steps. Current and power: sign and 15 bits (5 of exponent, 10: 1 in 2048). Voltage: 256 uV. */
constexpr uint8_t  kBits = kKeyBits;
constexpr uint16_t kNo = 0x7FFFu, kNoV = 0xFFFFu;
struct Fine {
    uint16_t lo[3], hi[3], mean[3];     // current, voltage, power
};
Fine s_f200[CFG_UI_FINE_200MS_N], s_f2s[CFG_UI_FINE_2S_N], s_f20s[CFG_UI_FINE_20S_N];
static_assert(CFG_UI_FINE_200MS_N * 1u == 200u && CFG_UI_FINE_2S_N * 8u == 2000u && CFG_UI_FINE_20S_N * 100u == 20000u, "the windows");
struct FineRing {
    Fine    *p;
    uint16_t n, ms;
    uint32_t made;
    Held     h;
    uint16_t now, nV, nI;               // ms of the point being made, and of them with a voltage, with a current
    int64_t  lo[3], hi[3], sum[3];      // nano
};
FineRing s_fine[kFine];   /* set up by reset() */
struct Ext {
    int64_t lo[3], hi[3];               // nano, of the steps since the last reading; lo > hi: none
} s_ext;

void none(Ext &e)
{
    for (uint8_t q = 0; q < 3u; q++) {
        e.lo[q] = INT64_MAX;
        e.hi[q] = INT64_MIN;
    }
}
void widen(Ext &e, uint8_t q, int64_t lo, int64_t hi)
{
    e.lo[q] = lo < e.lo[q] ? lo : e.lo[q];
    e.hi[q] = hi > e.hi[q] ? hi : e.hi[q];
}

void fresh(FineRing &r)
{
    r.now = r.nV = r.nI = 0u;
    for (uint8_t q = 0; q < 3u; q++) {
        r.lo[q]  = INT64_MAX;
        r.hi[q]  = INT64_MIN;
        r.sum[q] = 0;
    }
}

uint16_t code(int64_t x, uint8_t q)
{
    if (q == kV) {
        const uint64_t v = divSmall(divSmall((uint64_t)(x < 0 ? 0 : x) + 128000u, 1000u), 256u);
        return (uint16_t)(v > 0xFFFEu ? 0xFFFEu : v);
    }
    return x < 0 ? (uint16_t)(0x8000u | pack((uint64_t)-x, kBits)) : (uint16_t)pack((uint64_t)x, kBits);
}
int32_t keyOfCode(uint16_t c, uint8_t q) { return q == kV || c <= 0x7FFFu ? (int32_t)c : -(int32_t)(c & 0x7FFFu); }

/* One quantity of the point being made as it would be stored. False: nothing there. */
bool made(const FineRing &r, uint8_t q, Fine &f)
{
    if (r.hi[q] == INT64_MIN) {
        f.lo[q] = f.hi[q] = f.mean[q] = q == kV ? kNoV : kNo;
        return false;
    }
    const uint16_t n = q == kV ? r.nV : r.nI;
    f.lo[q]          = code(r.lo[q], q);
    f.hi[q]          = code(r.hi[q], q);
    f.mean[q]        = n != 0u ? code(divSigned(r.sum[q], n), q) : f.hi[q];   /* 0 ms: it came within the ms of the last one */
    return true;
}

/* ms of the same, x its means and e its ends: into the point being made, and on into the next ones */
void spread(FineRing &r, uint32_t ms, const int64_t (&x)[3], const Ext &e, bool volt, bool amp)
{
    do {
        const uint32_t room = (uint32_t)r.ms - r.now, t = ms < room ? ms : room;
        for (uint8_t q = 0; q < 3u; q++) {
            if (q == kV ? volt : amp) {
                r.lo[q] = e.lo[q] < r.lo[q] ? e.lo[q] : r.lo[q];
                r.hi[q] = e.hi[q] > r.hi[q] ? e.hi[q] : r.hi[q];
                r.sum[q] += x[q] * (int64_t)t;
            }
        }
        r.nV  = (uint16_t)(r.nV + (volt ? t : 0u));
        r.nI  = (uint16_t)(r.nI + (amp ? t : 0u));
        r.now = (uint16_t)(r.now + t);
        ms -= t;
        if (r.now == r.ms) {
            Fine f = {};
            for (uint8_t q = 0; q < 3u; q++) {
                (void)made(r, q, f);
            }
            r.p[r.made++ % r.n] = f;
            fresh(r);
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

void stopAt(Held &h, uint32_t made_, uint32_t after)
{
    h.event  = made_;                              /* the point being made has the event */
    h.stop   = made_ + (after != 0u ? after : 1u);
    h.paused = false;
}

}  // namespace

uint32_t pack(uint64_t x, uint8_t bits)
{
    const uint32_t one = 1u << bits;
    uint8_t        e   = 0u;
    uint32_t       h   = (uint32_t)(x >> 32);
    if (h != 0u) {   /* no 64-bit shift a step: this runs for every point of every frame */
        for (; h != 0u; h >>= 1) {
            e++;
        }
        e = (uint8_t)(e + 31u - bits);
    } else {
        for (h = (uint32_t)x >> bits; h > 1u; h >>= 1) {
            e++;
        }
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

uint32_t spanMs(uint8_t win) { return kSpanMs[win]; }

PA_COLD_SEC void reset()
{
    static PA_COLD_DATA const struct {
        Point   *p;
        Fine    *f;
        uint16_t n, nf;
        uint8_t  of, ms;
    } kUp[3] = {{s_fast, s_f200, kFast, CFG_UI_FINE_200MS_N, 1u, 1u}, {s_mid, s_f2s, kMid, CFG_UI_FINE_2S_N, kMidOf, 8u}, {s_slow, s_f20s, kSlow, CFG_UI_FINE_20S_N, kSlowOf, 100u}};
    for (uint8_t i = 0; i < 3u; i++) {
        s_ring[i].p  = kUp[i].p;
        s_ring[i].n  = kUp[i].n;
        s_ring[i].of = kUp[i].of;
        s_fine[i].p  = kUp[i].f;
        s_fine[i].n  = kUp[i].nf;
        s_fine[i].ms = kUp[i].ms;
    }
    for (Ring &r : s_ring) {
        r.made = 0u;
        r.h    = {};
        r.acc.clear();
    }
    s_run.clear();
    none(s_ext);
    s_end[0] = s_end[1] = 0u;
    for (FineRing &r : s_fine) {
        r.made = 0u;
        r.h    = {};
        fresh(r);
    }
}

void step(const UiShare::Ms &m)
{
    const uint32_t uv  = (m.v & UiShare::kMsV) * 4u;
    const bool     amp = (m.v & UiShare::kMsNone) == 0u;
    int64_t        x[3];
    Ext            e;
    x[kI] = (m.v & UiShare::kMsBig) != 0u ? (int64_t)m.i * 1024 : m.i;
    x[kV] = (int64_t)uv * 1000;
    const auto watt = [uv](int64_t na) {
        const int64_t f = ((int64_t)uv * na) >> 20;   /* uV x nA = 1e-6 nW; 1e6 = 2^20 / 1.048576 */
        return f + ((f * 3183) >> 16);
    };
    x[kP] = watt(x[kI]);
    e.lo[kV] = nano(m.vLo, kV);
    e.hi[kV] = nano(m.vHi, kV);
    e.lo[kI] = nano(keyOfCode(m.iLo, kI), kI);
    e.hi[kI] = nano(keyOfCode(m.iHi, kI), kI);
    e.lo[kP] = watt(e.lo[kI]);
    e.hi[kP] = watt(e.hi[kI]);
    for (uint8_t q = 0; q < 3u; q++) {
        widen(e, q, x[q], x[q]);   /* the ends are rounded, the mean is not */
        if (q == kV || amp) {
            widen(s_ext, q, e.lo[q], e.hi[q]);
        }
    }
    for (FineRing &r : s_fine) {
        if (!r.h.is(r.made)) {                       /* the trigger or PAUSE: the line stands still with its window */
            spread(r, m.v >> UiShare::kMsShift, x, e, true, amp);
        }
    }
}

void gap(uint32_t ms)
{
    const int64_t zero[3] = {0, 0, 0};
    for (FineRing &r : s_fine) {
        if (!r.h.is(r.made)) {
            const uint32_t all = (uint32_t)r.n * r.ms;
            spread(r, ms < all ? ms : all, zero, s_ext, false, false);
        }
    }
}

void add(const UiShare::Reading &r0, bool amp)
{
    UiShare::Reading x = r0;
    if (s_ext.lo[kV] <= s_ext.hi[kV]) {
        const uint32_t lo = (uint32_t)divSmall((uint64_t)s_ext.lo[kV], 1000u), hi = (uint32_t)divSmall((uint64_t)s_ext.hi[kV], 1000u);
        x.v[1] = lo < x.v[1] ? lo : x.v[1];
        x.v[2] = hi > x.v[2] ? hi : x.v[2];
    }
    x.i[1] = s_ext.lo[kI] < x.i[1] ? s_ext.lo[kI] : x.i[1];
    x.i[2] = s_ext.hi[kI] > x.i[2] ? s_ext.hi[kI] : x.i[2];
    x.p[1] = s_ext.lo[kP] < x.p[1] ? s_ext.lo[kP] : x.p[1];
    x.p[2] = s_ext.hi[kP] > x.p[2] ? s_ext.hi[kP] : x.p[2];
    none(s_ext);
    for (Ring &r : s_ring) {
        if (r.h.is(r.made)) {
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

PA_COLD_SEC void hold(uint8_t pre)
{
    const uint32_t after = 100u - (pre < 100u ? pre : 100u);
    s_end[0] = s_ring[0].made + 1u;
    s_end[1] = s_ring[0].made + (kFast * after / 100u != 0u ? kFast * after / 100u : 1u);
    for (Ring &r : s_ring) {
        stopAt(r.h, r.made, r.n * after / 100u);
    }
    stopAt(s_fine[0].h, s_fine[0].made, 1u);
    stopAt(s_fine[1].h, s_fine[1].made, CFG_UI_FINE_2S_N * after / 100u);
    stopAt(s_fine[2].h, s_fine[2].made, CFG_UI_FINE_20S_N * after / 100u);
}

PA_COLD_SEC void live()
{
    s_end[0] = s_end[1] = 0u;
    for (Ring &r : s_ring) {
        if (r.h.is(r.made)) {
            r.made = 0u;
            r.acc.clear();
        }
        r.h = {};
    }
    for (FineRing &r : s_fine) {
        if (r.h.is(r.made)) {
            r.made = 0u;
            fresh(r);
        }
        r.h = {};
    }
}

PA_COLD_SEC void pause()
{
    s_end[0] = s_end[1] = s_ring[0].made;
    for (Ring &r : s_ring) {   /* one without a point too: it went on under the word "Paused" */
        r.h = {r.made, r.made, true};
    }
    for (FineRing &r : s_fine) {
        r.h = {r.made, r.made, true};
    }
}

PA_COLD_SEC void resume(uint32_t ms)
{
    Point no = {};
    no.top   = 3u << 30;
    s_end[0] = s_end[1] = 0u;
    for (Ring &r : s_ring) {
        if (!r.h.paused) {
            continue;
        }
        r.h = {};
        r.acc.clear();
        const uint32_t k = ms / (r.of * kPointMs);
        for (uint32_t j = 0u; j < (k < r.n ? k : r.n); j++) {
            r.p[r.made++ % r.n] = no;
        }
    }
    for (FineRing &r : s_fine) {
        if (!r.h.paused) {
            continue;
        }
        r.h = {};
        fresh(r);
        const uint32_t k = ms / r.ms;
        for (uint32_t j = 0u; j < (k < r.n ? k : r.n); j++) {
            Fine f = {};
            for (uint8_t q = 0; q < 3u; q++) {
                (void)made(r, q, f);
            }
            r.p[r.made++ % r.n] = f;
        }
    }
}

bool held(uint8_t win)
{
    if (win >= kFine) {
        return ringOf(win).h.is(ringOf(win).made);
    }
    /* by its steps, or by its readings when no steps come */
    const bool readings = win < 2u ? s_end[win] != 0u && s_ring[0].made >= s_end[win] : s_ring[1].h.is(s_ring[1].made);
    return readings || s_fine[win].h.is(s_fine[win].made);
}

PA_COLD_SEC int mark(uint8_t win)
{
    const Ring &r = ringOf(win);
    if (win < 2u || r.h.stop == 0u || r.h.paused || r.made == r.h.event) {
        return -1;
    }
    const int k = (int)r.n - (int)(r.made - r.h.event);
    return k < 0 ? -1 : (2 * k + 1) * 500 / (int)r.n;
}

uint16_t count(uint8_t win, bool fine)
{
    if (fine) {
        const FineRing &r = s_fine[win];
        const uint32_t  n = r.made < r.n ? r.made : r.n;
        if (r.now == 0u) {
            return (uint16_t)n;
        }
        return (uint16_t)(n < r.n ? n + 1u : n);    /* the point being made is the newest, the oldest makes room */
    }
    const uint32_t e = endOf(win);
    return (uint16_t)(e < kPoints[win] ? e : kPoints[win]);
}

uint32_t pointMs(uint8_t win, bool fine) { return fine ? s_fine[win].ms : ringOf(win).of * kPointMs; }

int64_t nano(int32_t k, Q q)
{
    if (q == kV) {
        return (int64_t)k * 256000;
    }
    return k < 0 ? -(int64_t)unpack((uint32_t)-k, kBits) : (int64_t)unpack((uint32_t)k, kBits);
}

int32_t key(int64_t x, Q q) { return keyOfCode(code(x, (uint8_t)q), (uint8_t)q); }

const Point &at(uint8_t win, uint16_t k)
{
    const Ring &r = ringOf(win);
    return r.p[(endOf(win) - count(win, false) + k) % r.n];
}

int64_t nano(const Point &p, Q q, uint8_t which)
{
    if ((p.top >> 31) != 0u) {
        return kNone;
    }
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

Walk::Walk(uint8_t win, bool fine, Q q) : ok(false), win_(win), q_((uint8_t)q), fine_(fine), newest_(false), at_(0u), left_(count(win, fine))
{
    if (!fine) {
        const uint32_t each = pointMs(win, false);
        ago_                = left_ != 0u ? (uint32_t)(left_ - 1u) * each + each / 2u : 0u;
        return;
    }
    const FineRing &r = s_fine[win];
    newest_           = r.now != 0u;   /* the point being made comes last */
    left_             = (uint16_t)(left_ - (newest_ ? 1u : 0u));
    at_               = (uint16_t)((r.made - left_) % r.n);
    ago_              = r.now + (uint32_t)left_ * r.ms - r.ms / 2u;
}

bool Walk::next(Sample &s)
{
    s.ago = ago_;
    if (!fine_) {
        if (left_ == 0u) {
            return false;
        }
        left_--;
        ago_ -= pointMs(win_, false);
        const Point  &p = at(win_, at_++);
        const int64_t m = nano(p, (Q)q_, 0u);
        ok              = m != kNone;
        if (ok) {
            s.mean = key(m, (Q)q_);
            s.lo   = key(nano(p, (Q)q_, 1u), (Q)q_);
            s.hi   = key(nano(p, (Q)q_, 2u), (Q)q_);
        }
        return true;
    }
    const FineRing &r = s_fine[win_];
    Fine            now;
    const Fine     *p = &now;
    if (left_ != 0u) {
        left_--;
        ago_ -= r.ms;
        p   = &r.p[at_++];
        at_ = at_ == r.n ? 0u : at_;
    } else if (newest_) {
        newest_ = false;
        s.ago   = r.now / 2u;
        (void)made(r, q_, now);
    } else {
        return false;
    }
    ok = p->hi[q_] != (q_ == kV ? kNoV : kNo);
    if (ok) {
        s.lo   = keyOfCode(p->lo[q_], q_);
        s.hi   = keyOfCode(p->hi[q_], q_);
        s.mean = keyOfCode(p->mean[q_], q_);
    }
    return true;
}

Stat stat(uint8_t scope, Q q, uint32_t *ms)
{
    if (scope >= kRun) {
        if (ms != nullptr) {
            *ms = (q == kV ? s_run.n : s_run.nI) * kPointMs;
        }
        return s_run.stat(q);
    }
    const Ring    &g = ringOf(scope);
    const uint16_t n = count(scope, false);
    Stat           r = {0, INT64_MAX, INT64_MIN};
    uint32_t       w = 0u;
    for (uint32_t k = 1u; k <= n; k++) {
        const Point  &p  = g.p[(endOf(scope) - k) % g.n];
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
    if (ms != nullptr) {
        *ms = w * kPointMs;
    }
    if (w == 0u) {
        return {kNone, kNone, kNone};
    }
    r.mean = PanelText::mean(r.mean, w);
    return r;
}

}  // namespace PanelData
