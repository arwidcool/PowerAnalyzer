/*
 * board/SwapLogic.h - LOW to MID and back while OUT+ stands still: the charge that goes over the change, taken off the codes of
 * the sample ring in place. PORTABLE: test/swap_test.cpp runs it over raw records. The reference is the web app
 * (app/crates/pa-dsp/src/swap.rs and lift.rs): its shapes, its conditions, its points of 2.5 us. Only subtracted, never filtered,
 * held or cut: a change with one code that would leave 107..65534 stays as measured, whole.
 *
 * Integers only. What is taken off a sample follows from a Note and the sample's time alone, so the PC adds it back to the code
 * (pa-dsp devswap.rs does the same integer steps).
 *
 * Time: a sample is 1 us, more where the flags tell of a pause. Point k holds 2.5 us, as in the web app.
 */
#pragma once

#include <stdint.h>

#include "shared/SwapTables.h"

namespace SwapLogic {

constexpr uint32_t kQueue = 6u;    /* changes waiting for the samples behind them */
constexpr uint32_t kNotes = 40u;   /* kept until the ring is over their samples */
constexpr uint32_t kPerFrame = 16u, kFrame = 2048u;
constexpr uint32_t kAhead = 64u;     /* a change's first point lies at most so far ahead of its first good sample */
constexpr uint32_t kRingSafe = 12000u;   /* older samples are not looked at */
constexpr int32_t  kFloor = 107, kTop = 65534;   /* under: the end of LOW and MID, never changed or made */
constexpr uint16_t kNever = 0xFFFFu;
constexpr uint32_t kNoteBytes = 20u;
enum Kind : uint8_t { kUp, kBack, kLift, kHump };

/* What was taken off. at, len: the samples looked at, len of them from at on.
 * up:   began, again (kNever none): us from at. off: quarter us on the swing. amps: LOW ahead of it, 1/16 uA.
 * back: ph: 4 x us from the start of point t0 to at. amps: MID's level ahead of it.
 * lift: ph: the same from the start of the shape's first point. off: the shape's place in quarters of a point. amps: MID's level, raw.
 * hump: began: the middle of its rise, quarter us from at.
 * scale: codes per uA, MID 1/16384, LOW 1/256. */
struct Note {
    uint32_t at;
    uint16_t len;
    uint8_t  kind, ph;
    int8_t   off;
    int16_t  amps;
    uint16_t volts;   /* mV */
    int16_t  began;
    uint16_t again, scale;
    uint16_t left;   /* bit k: good sample k of the channel in the points at MID's edge stays as measured */
};

/* The bytes of a note in the stream header: kind, ph, off, paused, then eight u16, little-endian: at from the frame's first sample
 * (signed), len, amps, volts, began, again, scale, left. paused: us of pauses from the note's `at` to the frame's first sample. */
inline void pack(const Note &n, uint32_t first, uint32_t paused, uint8_t *b)
{
    const uint16_t w[8] = {(uint16_t)(n.at - first), n.len, (uint16_t)n.amps, n.volts, (uint16_t)n.began, n.again, n.scale, n.left};
    b[0] = n.kind;
    b[1] = n.ph;
    b[2] = (uint8_t)n.off;
    b[3] = (uint8_t)(paused > 255u ? 255u : paused);
    for (uint32_t k = 0u; k < 8u; k++) {
        b[4u + 2u * k] = (uint8_t)w[k];
        b[5u + 2u * k] = (uint8_t)(w[k] >> 8);
    }
}

struct Cal {
    int32_t lowNa, midNa;   /* added to the nominal current */
    int32_t dgLow, dgMid;   /* gain less 1, 1/2^24 */
};

struct Change {
    uint32_t pos;    /* the first good sample of the new range */
    uint32_t stop;   /* the first sample of another one */
    int32_t  amps;   /* nA ahead of it */
    int32_t  t0;     /* point from pos's on */
    uint8_t  up, ph, hand, stopped, done;
};

struct State {
    uint32_t scan;       /* looked for a change up to here */
    uint32_t came;       /* the last change */
    uint32_t hint;       /* hints taken */
    uint32_t hintTo;     /* look until here */
    uint32_t horizon;    /* nothing before it is changed any more */
    uint32_t written;    /* notes */
    uint32_t left;       /* changes left as measured: the end of a range, no room for a note */
    uint8_t  range, looking, begun, cameKnown;
    Change   q[kQueue];
    uint32_t n;          /* of q */
    Note     note[kNotes];
};

inline uint32_t ran(uint8_t f) { return ((uint32_t)(f >> 5) & 6u) | ((uint32_t)(f >> 3) & 1u); }
inline bool     good(uint8_t f) { return (f & 0x30u) == 0u; }
inline int32_t  floorDiv10(int32_t v) { return v >= 0 ? v / 10 : -((9 - v) / 10); }
inline int32_t  absv(int32_t v) { return v < 0 ? -v : v; }
inline bool     before(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }

/* The last row at or under x, len - 2 at most, and how far to the next, 1/16384, 0 at least. */
template <typename T>
inline uint32_t place(const T *row, uint32_t len, int32_t x, int32_t &u)
{
    uint32_t k = 0u;
    while (k + 2u < len && row[k + 1u] <= x) {
        k++;
    }
    const int32_t d = x - row[k];
    u = d > 0 ? (int32_t)(((int64_t)d << 14) / (int32_t)(row[k + 1u] - row[k])) : 0;
    return k;
}

/* Up to four rows with their weights, 1/16384. */
struct Mix {
    const int16_t *row[4];
    int32_t        w[4];
    int32_t        add;   /* on every value of the first two rows, uA */
    void at(uint32_t k, int32_t &v) const
    {
        v = 0;
        for (uint32_t i = 0u; i < 4u; i++) {
            v += w[i] != 0 ? w[i] * (row[i][k] + (i < 2u ? add : 0)) : 0;
        }
    }
    /* uA x 64 at index x / den of rows of len values, 0 behind them */
    int32_t value(uint32_t x, uint32_t den, uint32_t len) const
    {
        if (x > (len - 1u) * den) {
            return 0;
        }
        const uint32_t k = x / den < len - 2u ? x / den : len - 2u, z = x - k * den;
        int32_t a, b;
        at(k, a);
        at(k + 1u, b);
        const int64_t s = (int64_t)(a >> 4) * (int32_t)(den - z) + (int64_t)(b >> 4) * (int32_t)z;
        return (int32_t)(((s >> 4) * (int32_t)(65536u / den)) >> 16);
    }
};

constexpr int32_t kLoads[5] = {200, 250, 310, 400, 520};
constexpr int32_t kTallAt[3] = {3300, 4000, 5000}, kUpTall[3] = {16187, 16531, 16990}, kSwingTall[3] = {15270, 16433, 18383};
constexpr int32_t kVolts[6] = {3300, 4000, 5000, 8000, 12000, 15000};

/* uA ahead of the change in 1/16 uA, OUT+ in mV. */
inline void mixUp(Mix &m, const Tables &t, int32_t amps16, int32_t mv, bool swing)
{
    const int32_t low = amps16 < 150 * 16 ? 150 * 16 : amps16;
    int32_t       u, v, w;
    uint32_t      i = 0u;
    if (amps16 < kLoads[0] * 16) {
        u = (low - kLoads[0] * 16) * 16384 / ((kLoads[1] - kLoads[0]) * 16);
    } else {
        int32_t row[5];
        for (uint32_t k = 0u; k < 5u; k++) {
            row[k] = kLoads[k] * 16;
        }
        i = place(row, 5u, low, u);
        u = u > 21299 ? 21299 : u;   /* 1.3 */
    }
    const uint32_t j = place(kTallAt, 3u, mv, w);
    w = w > 16384 ? 16384 : w;
    const int32_t *tall  = swing ? kSwingTall : kUpTall;
    int32_t        tallf = (int32_t)((tall[j] * (int64_t)(16384 - w) + tall[j + 1u] * (int64_t)w) >> 14);
    const uint32_t n     = place(kVolts, 6u, mv, v);
    v = v > 16384 ? 16384 : v;
    const int32_t share = amps16 >= 150 * 16 ? 16384 : amps16 <= 0 ? 0 : amps16 * 16384 / (150 * 16);
    tallf = (int32_t)(((int64_t)tallf * share) >> 14);
    m.w[0]   = (int32_t)(((int64_t)(16384 - u) * tallf) >> 14);
    m.w[1]   = (int32_t)(((int64_t)u * tallf) >> 14);
    m.w[2]   = (int32_t)(((int64_t)(16384 - v) * (16384 - share)) >> 14);
    m.w[3]   = (int32_t)(((int64_t)v * (16384 - share)) >> 14);
    m.add    = swing ? 0 : kUpsOff;
    m.row[0] = swing ? t.swings[i] : t.ups[i];
    m.row[1] = swing ? t.swings[i + 1u] : t.ups[i + 1u];
    m.row[2] = swing ? t.swingsNone[n] : t.upsNone[n];
    m.row[3] = swing ? t.swingsNone[n + 1u] : t.upsNone[n + 1u];
}

/* uA x 64 of the way up `us` behind MID's first reading, and of the swing `q` quarter us behind the next one. */
inline int32_t upAt(const Mix &m, int32_t us)
{
    if (us < 0) {
        return 0;
    }
    const uint32_t x = us < 60 ? (uint32_t)us * 5u : 300u + (uint32_t)(us - 60);   /* 1/5 of an index */
    return m.value(x, 5u, 80u);
}
inline int32_t swingAt(const Mix &m, int32_t q)
{
    const int32_t x = q < 160 ? q * 10 : 1600 + (q - 160);   /* 1/40 of an index: 1 us, past 40 us 10 us */
    return m.value(x < 0 ? 0u : (uint32_t)x, 40u, 69u);
}

constexpr int32_t kAtLevel[3] = {90, 140, 180};

/* uA x 64 that LOW lacks k points behind the way back: amps16 x the share of MID's level (x 1000) */
inline int32_t backAt(const Tables &t, int32_t amps16, int32_t k)
{
    int32_t        u;
    const uint32_t i = place(kAtLevel, 3u, amps16 >> 4, u);
    u = u > 16384 ? 16384 : u;
    const int32_t  q     = k / 4 > 39 ? 39 : k / 4;
    const int32_t  share = (t.share[i][q] * (16384 - u) + t.share[i + 1u][q] * u) >> 14;
    return (int32_t)(((int64_t)amps16 * share * 4) / 1000);
}

/* The wave ahead of LOW: uA x 64 at point k of its shape, from MID's raw level in 1/16 uA. */
inline void liftRow(int32_t *row, const Tables &t, int32_t level16, int32_t mv)
{
    static constexpr int32_t kAt[5] = {1000, 4000, 8000, 12000, 15000};
    int32_t                  u;
    const uint32_t           i = place(kAt, 5u, mv, u);
    u = u > 16384 ? 16384 : u;
    for (uint32_t k = 0u; k < 55u; k++) {
        const int32_t a = t.by[i][k] * level16 / 250 + t.on[i][k] * 64;   /* x 1000 x 1/16 -> x 64 */
        const int32_t b = t.by[i + 1u][k] * level16 / 250 + t.on[i + 1u][k] * 64;
        row[k] = a + (int32_t)(((int64_t)(b - a) * u) >> 14);
    }
}
/* at x points in quarters */
inline int32_t liftAt(const int32_t *row, int32_t x4)
{
    if (x4 < 0) {
        return 0;
    }
    if (x4 >= 54 * 4) {
        return row[54];
    }
    const int32_t k = x4 >> 2;
    return (row[k] * (4 - (x4 & 3)) + row[k + 1] * (x4 & 3)) >> 2;
}

inline void mixHump(Mix &m, const Tables &t, int32_t mv)
{
    int32_t        v;
    const uint32_t n = place(kVolts, 6u, mv, v);
    v        = v > 16384 ? 16384 : v;
    m        = Mix{{t.humps[n], t.humps[n + 1u], nullptr, nullptr}, {16384 - v, v, 0, 0}, 0};
}
/* q: quarter us from the middle of its rise */
inline int32_t humpAt(const Mix &m, int32_t q)
{
    q += 80;   /* from -20 us */
    const int32_t x = q < 320 ? q * 10 : 3200 + (q - 320);   /* 1/40: 1 us, past 80 us 10 us */
    return q < 0 || x >= 89 * 40 ? 0 : m.value((uint32_t)x, 40u, 90u);
}

inline int32_t codes(int32_t ua64, uint16_t scale, uint8_t kind)
{
    const uint32_t sh = kind == kBack ? 14u : 20u;
    return (int32_t)(((int64_t)ua64 * scale + ((int64_t)1 << (sh - 1u))) >> sh);
}

/* A note made ready, then what is off the code of each of its samples. */
struct Shape {
    const Note *n;
    Mix         up, swing;
    int32_t     row[55];
    uint32_t    pos;
    int32_t     us;   /* of pos from n->at */

    void set(const Note &note, const Tables &t)
    {
        n   = &note;
        pos   = note.at;
        us    = 0;
        bit   = -1;
        edges = 0;
        const int32_t a = note.amps, mv = note.volts;
        if (note.kind == kUp) {
            mixUp(up, t, a, mv, false);
            mixUp(swing, t, a, mv, true);
        } else if (note.kind == kLift) {
            liftRow(row, t, a, mv);
        } else if (note.kind == kHump) {
            mixHump(up, t, mv);
        }
    }
    /* The points the app draws its line over, at MID's edge. A sample there that would leave the range stays as measured and is
     * told (Note::left); the app has nothing of its value. */
    bool edge() const
    {
        if (n->kind != kUp || n->again == kNever) {
            return false;
        }
        const int32_t p = floorDiv10(4 * us + n->ph), from = floorDiv10(4 * n->again + n->ph - 4), to = floorDiv10(4 * n->again + n->ph + 12 + 9);
        return p >= from && p < to;
    }
    int32_t bit, edges;   /* of the last sample: its place in `left`, or -1 */

    /* codes off sample p, in order from n->at on. flags: the ring's, mask its size less 1 */
    int32_t off(const uint8_t *flags, uint32_t mask, const Tables &t, uint32_t p)
    {
        while (before(pos, p)) {
            pos++;
            us += 1 + (int32_t)ran(flags[pos & mask]);
        }
        const uint8_t f = flags[p & mask];
        bit = edge() && (f & 7u) == 1u && (f & 0x30u) == 0u ? edges++ : -1;
        if (bit >= 0 && bit < 16 && (n->left >> bit & 1u) != 0u) {
            return 0;
        }
        int32_t v;
        switch (n->kind) {
        case kUp:
            v = n->again != kNever && us >= n->again ? swingAt(swing, 4 * (us - n->again) + n->off) : upAt(up, us - n->began);
            break;
        case kBack: v = backAt(t, n->amps, floorDiv10(4 * us + n->ph)); break;
        case kLift: {
            const int32_t k = floorDiv10(4 * us + n->ph);
            v = k >= 0 && k < 55 ? liftAt(row, 4 * k - n->off) : 0;
            break;
        }
        default: v = humpAt(up, 4 * us - n->began); break;
        }
        return codes(v, n->scale, n->kind);
    }
};

inline uint8_t chanOf(uint8_t kind) { return kind == kBack ? 0u : 1u; }

/*
 * Env: uint16_t *rx; const uint8_t *fl; uint32_t mask; const Tables *tab;
 *      uint32_t hints(); uint32_t hintAt(uint32_t i);   a change of range is at or behind it
 *      bool cal(uint32_t pos, Cal &c);   false: nothing to correct there
 *      bool moving(uint32_t pos); bool startNear(uint32_t pos); bool hand();
 *      uint32_t phase(uint32_t pos);     0..9, the test's points as the app's
 *      void took(uint32_t pos, uint8_t channel, int32_t codes);
 */
template <class Env>
struct Engine {
    State &s;
    Env   &e;
    uint32_t done = 0u;

    uint8_t  fl(uint32_t p) const { return e.fl[p & e.mask]; }
    uint16_t code(uint32_t p) const { return e.rx[p & e.mask]; }

    /* The code as measured: what a note before took off is put back. */
    int32_t rawCode(uint32_t p)
    {
        int32_t       c  = code(p);
        const uint8_t f  = fl(p);
        const uint32_t have = s.written < kNotes ? s.written : kNotes;
        for (uint32_t k = 0u; k < have; k++) {
            const Note &n = s.note[(s.written - 1u - k) % kNotes];
            if (p - n.at < n.len && (f & 7u) == chanOf(n.kind) && good(f) && code(p) >= kFloor) {
                Shape h;
                h.set(n, *e.tab);
                if (n.kind == kUp && n.left != 0u) {   /* the edge's samples ahead of p count */
                    for (uint32_t i = n.at; i != p; i++) {
                        if ((fl(i) & 7u) == 1u && good(fl(i))) {
                            (void)h.off(e.fl, e.mask, *e.tab, i);
                        }
                    }
                }
                c += h.off(e.fl, e.mask, *e.tab, p);
            }
        }
        return c;
    }

    /* A place in the stream with its time. */
    struct At {
        uint32_t pos;
        int32_t  us;
    };
    void next(At &a) const
    {
        a.pos++;
        a.us += 1 + (int32_t)ran(fl(a.pos));
    }
    void prev(At &a) const
    {
        a.us -= 1 + (int32_t)ran(fl(a.pos));
        a.pos--;
    }
    static int32_t pointOf(int32_t us, uint32_t ph) { return floorDiv10(4 * us + (int32_t)ph); }
    /* the first sample in point p or later, from the change */
    At seek(uint32_t pos0, uint32_t ph, int32_t p) const
    {
        At a = {pos0, 0};
        while (pointOf(a.us, ph) >= p && a.pos != done - kRingSafe) {
            prev(a);
        }
        while (pointOf(a.us, ph) < p && before(a.pos, done)) {
            next(a);
        }
        return a;
    }

    /* The point that a (going back) is at the end of: its range, the sum of its good codes, how many; floored: one of them at the end. */
    struct Pt {
        int32_t  p;
        uint32_t sum, n;
        uint8_t  ch;
        bool     floored;
        uint32_t first;
    };
    Pt pointBack(At &a, uint32_t ph)
    {
        Pt q = {pointOf(a.us, ph), 0u, 0u, 3u, false, a.pos};
        do {
            const uint8_t f = fl(a.pos), ch = f & 7u;
            if (ch <= 2u && good(f)) {
                if (q.n == 0u) {
                    q.ch = ch;
                }
                if (ch == q.ch) {
                    const int32_t c = rawCode(a.pos);
                    q.sum += (uint32_t)c;
                    q.n++;
                    q.floored = q.floored || (ch < 2u && c < kFloor);
                }
            } else if (ch <= 2u && q.n == 0u) {
                q.ch = ch;
            }
            q.first = a.pos;
            prev(a);
        } while (pointOf(a.us, ph) == q.p);
        return q;
    }

    /* nA of a point's codes in LOW or MID; raw: nominal */
    static int32_t naOf(const Pt &q, const Cal *c)
    {
        const uint32_t c256 = (q.sum << 8) / q.n;
        const int32_t  nv   = (int32_t)(((uint64_t)c256 * 2500000000u) >> 24) - 50080000;
        int32_t        na   = nv / (q.ch == 0u ? 4000 : 40);
        if (c != nullptr) {
            na += (int32_t)(((int64_t)na * (q.ch == 0u ? c->dgLow : c->dgMid)) >> 24);
            na += q.ch == 0u ? c->lowNa : c->midNa;
        }
        return na;
    }

    static int32_t uvOfCode(int32_t c) { return (int32_t)(((int64_t)c * 16236296) >> 16); }

    /* Mean OUT+ of points [from, to), uV; false under 6 readings. */
    bool volts(const Change &c, int32_t from, int32_t to, int32_t &uv)
    {
        At      a   = seek(c.pos, c.ph, from);
        int32_t low = 0, sum = 0, n = 0;
        for (uint32_t p = a.pos - 1u, k = 0u; k < 12u; k++, p--) {
            if ((fl(p) & 7u) == 0u && good(fl(p))) {
                low = code(p);
                break;
            }
            if ((fl(p) & 7u) < 3u) {
                break;
            }
        }
        for (; before(a.pos, done) && pointOf(a.us, c.ph) < to; next(a)) {
            const uint8_t f = fl(a.pos), ch = f & 7u;
            if (ch == 3u && good(f)) {
                int32_t v = uvOfCode(code(a.pos));
                if (!c.hand && low > 49545 && v > 8000000) {
                    v -= lean(low, v);
                }
                sum += v - 4000000;
                n++;
            } else if (ch < 3u && good(f)) {
                low = ch == 0u ? code(a.pos) : 0;
            }
        }
        uv = n != 0 ? sum / n + 4000000 : 0;
        return n >= 6;
    }

    /* LOW near its end lifts the reading of OUT+, uV (pa-dsp lift.rs) */
    static int32_t lean(int32_t lowCode, int32_t uv)
    {
        static constexpr int32_t kAt[6] = {8000000, 10000000, 11000000, 12000000, 13000000, 15000000};
        static constexpr int32_t kBy[6] = {5, 90, 105, 130, 137, 66};
        const int32_t            over   = (int32_t)(((int64_t)lowCode * 2500000 >> 16) - 50080) / 4 - 460;
        if (over <= 0) {
            return 0;
        }
        int32_t        u;
        const uint32_t i = place(kAt, 6u, uv, u);
        u = u > 16384 ? 16384 : u;
        return (int32_t)((kBy[i] * (int64_t)(16384 - u) + kBy[i + 1u] * (int64_t)u) >> 14) * over;
    }

    /* Room in the ring of notes and in the frames it lies in. */
    bool room(const Note &n)
    {
        const Note &old = s.note[s.written % kNotes];
        if (s.written >= kNotes && done - old.at < e.mask + 1u) {
            return false;
        }
        const uint32_t have = s.written < kNotes ? s.written : kNotes;
        for (uint32_t f = n.at / kFrame; f != (n.at + n.len - 1u) / kFrame + 1u; f++) {
            uint32_t in = 0u;
            for (uint32_t k = 0u; k < have; k++) {
                const Note &m = s.note[(s.written - 1u - k) % kNotes];
                in += m.at / kFrame <= f && (m.at + m.len - 1u) / kFrame >= f ? 1u : 0u;
            }
            if (in >= kPerFrame) {
                return false;
            }
        }
        return true;
    }

    /* Take it off the ring, all of it or nothing. */
    void apply(Note n)
    {
        if (n.len == 0u || before(n.at, s.horizon) || !room(n)) {
            s.left++;
            return;
        }
        Shape h;
        for (uint32_t pass = 0u; pass < 2u; pass++) {
            h.set(n, *e.tab);
            for (uint32_t p = n.at; p != n.at + n.len; p++) {
                const uint8_t f = fl(p);
                const int32_t c = code(p);
                if ((f & 7u) != chanOf(n.kind) || !good(f)) {
                    continue;
                }
                const int32_t d = h.off(e.fl, e.mask, *e.tab, p), to = c - d;   /* every one: the edge's are counted */
                if (d == 0 || c < kFloor) {
                    continue;
                }
                if (pass == 0u) {
                    if (to < kFloor || to > kTop) {
                        if (h.bit >= 0 && h.bit < 16) {
                            n.left = (uint16_t)(n.left | 1u << h.bit);
                            continue;
                        }
                        s.left++;
                        return;
                    }
                } else {
                    e.rx[p & e.mask] = (uint16_t)to;
                    e.took(p, chanOf(n.kind), d);
                }
            }
        }
        s.note[s.written % kNotes] = n;
        s.written++;
    }

    static uint16_t scaleOf(uint8_t kind, const Cal &c)
    {
        const int32_t base = kind == kBack ? 26844 : 17180, dg = kind == kBack ? c.dgLow : c.dgMid;
        return (uint16_t)(base - (int32_t)(((int64_t)base * dg) >> 24));
    }
    static int16_t amps16(int32_t na) { return (int16_t)((na * 2 + (na < 0 ? -62 : 62)) / 125); }
    static uint16_t mvOf(int32_t uv) { return (uint16_t)(uv < 0 ? 0 : uv > 65000000 ? 65000 : (uv + 500) / 1000); }

    /* A note over points [from, to) of the change. */
    Note window(const Change &c, uint8_t kind, int32_t from, int32_t to, At *first = nullptr)
    {
        At   a = seek(c.pos, c.ph, from);
        Note n = {};
        n.at   = a.pos;
        n.kind = kind;
        const int32_t ph = 4 * a.us + c.ph - 10 * from;
        n.ph   = (uint8_t)(ph < 0 ? 0 : ph > 15 ? 15 : ph);
        if (first != nullptr) {
            *first = a;
        }
        while (before(a.pos, done) && pointOf(a.us, c.ph) < to) {
            next(a);
        }
        n.len = (uint16_t)(a.pos - n.at);
        return n;
    }

    /* The wave ahead of LOW, out of MID: taken off where the samples show it. t0: the point behind MID's last. */
    void lift(const Change &c, const Cal &cal)
    {
        At      a = {c.pos, 0};
        int32_t sum = 0, nn = 0, pts[55], xs[55];
        uint32_t np = 0u;
        int64_t sq = 0;
        At      v  = seek(c.pos, c.ph, c.t0);
        int32_t uv = -1;
        for (uint32_t k = 0u; k < 60u && uv < 0; k++) {
            prev(v);
            uv = (fl(v.pos) & 7u) == 3u && good(fl(v.pos)) ? uvOfCode(code(v.pos)) : -1;
        }
        a = seek(c.pos, c.ph, c.t0);
        prev(a);
        while (c.t0 - pointOf(a.us, c.ph) <= 170 && before(s.came, a.pos + 1u)) {
            const Pt q = pointBack(a, c.ph);
            const int32_t back = c.t0 - q.p;
            if (q.ch != 1u || q.n == 0u) {
                continue;
            }
            const int32_t na = naOf(q, nullptr);
            if (back > 80 && back <= 170) {
                sum += na;
                sq += (int64_t)na * na;
                nn++;
            }
            if (back <= 55 && np < 55u) {
                pts[np] = na;
                xs[np]  = 55 - back;
                np++;
            }
        }
        if (nn < 72 || uv < 800000 || np < 44u) {
            return;
        }
        const int32_t level = sum / nn;
        if (sq / nn - (int64_t)level * level > (int64_t)100000 * 100000 || level < -20000 || level >= 700000) {
            return;
        }
        Note n = window(c, kLift, c.t0 - 55, c.t0);
        n.amps  = amps16(level);
        n.volts = mvOf(uv);
        n.scale = scaleOf(kLift, cal);
        int32_t row[55];
        liftRow(row, *e.tab, n.amps, n.volts);
        for (uint32_t k = 0u; k < np; k++) {
            pts[k] = (int32_t)((int64_t)(pts[k] - level) * 64 / 1000);
        }
        int64_t best = INT64_MAX;
        for (int32_t sh = -12; sh <= 12; sh++) {
            int64_t left = 0;
            for (uint32_t k = 0u; k < np; k++) {
                const int32_t d = pts[k] - liftAt(row, 4 * xs[k] - sh);
                left += (int64_t)d * d;
            }
            if (left < best) {
                best  = left;
                n.off = (int8_t)sh;
            }
        }
        int64_t xy = 0, xx = 0;
        for (uint32_t k = 0u; k < np; k++) {
            const int32_t w = liftAt(row, 4 * xs[k] - n.off);
            xy += (int64_t)pts[k] * w;
            xx += (int64_t)w * w;
        }
        if (xx > 0 && xy * 10 >= xx * 6 && xy * 10 < xx * 15) {
            apply(n);
        }
    }

    /* Squares left about their mean, with the hump at `d` quarter us behind `from` and without it (uA). */
    bool humpFits(const Mix &m, uint32_t pos, int32_t q0, int32_t d, const Cal &cal, int32_t &with, int32_t &without)
    {
        At a = {pos, q0};   /* q0: quarter us of pos behind from */
        while (a.us < d - 80) {
            a.pos++;
            a.us += 4 * (1 + (int32_t)ran(fl(a.pos)));
        }
        int32_t n = 0;
        int64_t s1 = 0, q1 = 0, s2 = 0, q2 = 0;
        for (; before(a.pos, done) && a.us < d + 180; a.pos++, a.us += 4 * (1 + (int32_t)ran(fl(a.pos)))) {
            const uint8_t f = fl(a.pos);
            if ((f & 7u) != 1u || !good(f) || code(a.pos) < kFloor) {
                continue;
            }
            const int32_t nv = (int32_t)(((uint64_t)(uint32_t)rawCode(a.pos) * 2500000000u) >> 16) - 50080000;
            const int32_t ua = (nv / 40 + cal.midNa) / 1000, r = ua - (humpAt(m, a.us - d) >> 6);
            s1 += ua;
            q1 += (int64_t)ua * ua;
            s2 += r;
            q2 += (int64_t)r * r;
            n++;
        }
        if (n < 30) {
            return false;
        }
        const int64_t w = q1 - s1 * s1 / n, v = q2 - s2 * s2 / n;
        without = (int32_t)(w < 1 ? 1 : w > 1000000000 ? 1000000000 : w);
        with    = (int32_t)(v > 2000000000 ? 2000000000 : v);
        return true;
    }

    /* Range set by hand: the FETs change and the stream follows later, the hump lies ahead of LOW in MID. */
    void hump(const Change &c, const Cal &cal, int32_t uv)
    {
        Mix m;
        mixHump(m, *e.tab, mvOf(uv));
        /* from: 1 ms ahead of point t0 */
        At      a    = seek(c.pos, c.ph, c.t0 - 400);
        const int32_t q0 = 4 * a.us + c.ph - 10 * (c.t0 - 400);
        const int32_t last = 4000 - 180;   /* quarter us */
        int32_t at = -1, bw = 0, bo = 1;
        auto    look = [&](int32_t d) {
            int32_t w, o;
            if (humpFits(m, a.pos, q0, d, cal, w, o) && (at < 0 || (int64_t)w * bo < (int64_t)bw * o)) {
                at = d;
                bw = w;
                bo = o;
            }
        };
        for (int32_t d = 0; d < last; d += 16) {   /* 4 us, then 1, then 1/4 */
            look(d);
        }
        for (int32_t d = at - 16, to = at + 16; at >= 0 && d <= to; d += 4) {
            look(d);
        }
        for (int32_t d = at - 4, to = at + 4; at >= 0 && d <= to; d++) {
            look(d);
        }
        if (at < 0 || (int64_t)bw * 100 >= (int64_t)bo * 15) {
            return;
        }
        const int32_t tick = 10 * (c.t0 - 400) + (at < 0 ? 0 : at);   /* quarter us from the change */
        const int32_t from = floorDiv10(tick - 100), end = floorDiv10(tick + 700 + 9);
        At            f;
        Note          n = window(c, kHump, from, end < c.t0 ? end : c.t0, &f);
        n.volts = mvOf(uv);
        n.scale = scaleOf(kHump, cal);
        n.began = (int16_t)(tick - (4 * f.us + c.ph));
        apply(n);
    }

    /* A change at pos, the first good sample of range `to` after `was`. stopPrev: handled by the scan. */
    void change(uint32_t pos, uint8_t was, uint8_t to)
    {
        Change c = {};
        c.pos  = pos;
        c.up   = to == 1u;
        c.ph   = (uint8_t)e.phase(pos);
        c.hand = e.hand();
        Cal cal;
        if (!s.cameKnown || !((was == 0u && to == 1u) || (was == 1u && to == 0u)) || !e.cal(pos, cal)) {
            return;
        }
        /* t0: the point behind the last one of the old range with a value */
        At a = {pos, 0};
        while (pointOf(a.us, c.ph) >= 0 && a.pos != done - kRingSafe) {
            prev(a);
        }
        Pt q = pointBack(a, c.ph);
        for (uint32_t k = 0u; k < 40u && !(q.ch == was && q.n != 0u && !q.floored); k++) {
            q = pointBack(a, c.ph);
        }
        if (q.ch != was) {
            return;
        }
        c.t0 = q.p + 1;
        const At cameAt = seek(pos, c.ph, c.t0);
        At       z      = cameAt;
        uint32_t held   = 0u;
        while (before(s.came, z.pos) && held < 110u) {
            prev(z);
            held = (uint32_t)(cameAt.us - z.us) * 4u / 10u;
        }
        const bool lasted = held >= 40u;
        int32_t    uv     = 0;
        const bool haveUv = volts(c, c.t0 - 26, c.t0, uv);
        if (was == 1u && !c.hand) {
            lift(c, cal);
        }
        if (was == 1u && c.hand && haveUv && uv >= 3000000) {
            hump(c, cal, uv);
        }
        if (!lasted || !haveUv || uv < 3000000) {
            return;
        }
        if (c.up) {
            int32_t  sum = 0;
            uint32_t n   = 0u;
            a = seek(pos, c.ph, c.t0);
            prev(a);
            while (n < 6u && before(s.came, a.pos + 1u)) {
                q = pointBack(a, c.ph);
                if (q.ch == 0u && q.n != 0u && !q.floored) {
                    Cal k;
                    if (!e.cal(q.first, k)) {
                        return;
                    }
                    sum += naOf(q, &k);
                    n++;
                }
            }
            if (n == 0u) {
                return;
            }
            c.amps = sum / (int32_t)n;
            if (c.amps < -15000 || c.amps >= 620000 || (c.hand && (c.amps < -11000 || c.amps >= 540000))) {
                return;
            }
        } else {
            int32_t sum = 0, nn = 0;
            int64_t sq = 0;
            a = seek(pos, c.ph, c.t0 - 80);
            prev(a);
            while (c.t0 - pointOf(a.us, c.ph) <= 170 && before(s.came, a.pos + 1u)) {
                q = pointBack(a, c.ph);
                Cal k;
                if (q.ch == 1u && q.n != 0u && !q.floored && c.t0 - q.p <= 170 && e.cal(q.first, k)) {
                    const int32_t na = naOf(q, &k);
                    sum += na;
                    sq += (int64_t)na * na;
                    nn++;
                }
            }
            if (nn < 72) {
                return;
            }
            c.amps = sum / nn;
            if (sq / nn - (int64_t)c.amps * c.amps > (int64_t)100000 * 100000 || c.amps < -50000 || c.amps >= 700000) {
                return;
            }
        }
        if (s.n == kQueue) {
            s.left++;
            return;
        }
        s.q[s.n++] = c;
    }

    /* The queue's first: all it looks at is here. */
    bool ripe(const Change &c)
    {
        const int32_t end = c.t0 + (c.up ? 280 : 160);
        At            a   = {c.pos, 0};
        while (before(a.pos, done - 1u) && pointOf(a.us, c.ph) < end + 1) {
            next(a);
        }
        if (pointOf(a.us, c.ph) < end + 1) {
            return false;
        }
        if (!c.up || c.stopped) {
            return true;
        }
        while (before(a.pos, done - 1u) && pointOf(a.us, c.ph) < c.t0 + 403) {
            next(a);
        }
        return pointOf(a.us, c.ph) >= c.t0 + 403;
    }

    void work(Change &c)
    {
        static constexpr int32_t kLow[6] = {0, 200000, 250000, 310000, 415000, 520000}, kUpUv[6] = {0, 10100, 12700, 16100, 23500, 27300};
        const int32_t            end     = c.t0 + (c.up ? 280 : 160);
        int32_t                  u, a = 0, b = 0, m = 0, z = 0;
        const uint32_t           i    = place(kLow, 6u, c.amps, u);
        const int32_t            want = kUpUv[i] + (int32_t)(((int64_t)(kUpUv[i + 1u] - kUpUv[i]) * u) >> 14);
        const bool               haveA = volts(c, c.t0 - 26, c.t0, a), haveB = volts(c, c.t0 + 6, c.t0 + 30, b);
        const bool               seen = haveA && haveB && (b - a) * 2 >= want;
        /* LOW just behind the way back, and late */
        int32_t  first = 0, late = 0;
        uint32_t nf = 0u, nl = 0u;
        if (!c.up) {
            At p = seek(c.pos, c.ph, c.t0 + 160);
            prev(p);
            while (pointOf(p.us, c.ph) >= c.t0) {
                const Pt q = pointBack(p, c.ph);
                Cal      k;
                if (q.p >= c.t0 && q.ch == 0u && q.n != 0u && !q.floored && e.cal(q.first, k)) {
                    const bool stopped = c.stopped && !before(q.first, c.stop);
                    if (!stopped && q.p < c.t0 + 12) {
                        first += naOf(q, &k);
                        nf++;
                    }
                    if (!stopped && q.p >= c.t0 + 110) {
                        late += naOf(q, &k);
                        nl++;
                    }
                }
            }
        }
        const bool moving = e.moving(c.pos);
        bool       on     = true;
        if (moving) {
            const bool haveM = volts(c, c.t0 - 200, c.t0 - 100, m), haveZ = volts(c, end - 40, end, z);
            const bool still = (!haveA || !haveM || absv(a - m) < 3000) && (!haveA || !haveZ || absv(a - z) < 5000);
            const bool sure  = c.up && want >= 10000 && haveA && haveB && (int64_t)(b - a) * 10 >= (int64_t)want * 7 && (int64_t)(b - a) * 10 < (int64_t)want * 14;
            on = !e.startNear(c.pos) && (still || sure);
        }
        on = on && (!c.up || want < 6000 || seen);
        if (c.hand) {
            on = on && (c.up ? c.amps < 40000 || seen : c.amps < 20000 || (nf != 0u && (int64_t)first * 2 < (int64_t)c.amps * (int32_t)nf));
        }
        if (!on) {
            return;
        }
        if (!c.up && !(c.amps < 20000 || nl == 0u || (int64_t)late * 2 > (int64_t)c.amps * (int32_t)nl)) {
            c.amps = 0;   /* nothing is lacking */
        }
        Cal cal;
        if (!e.cal(c.pos, cal)) {
            return;
        }
        /* up to the next change */
        int32_t to = c.t0 + (c.up ? 402 : 160);
        if (c.stopped) {
            At p = seek(c.pos, c.ph, c.t0);
            while (before(p.pos, c.stop) && pointOf(p.us, c.ph) < to) {
                next(p);
            }
            int32_t at = pointOf(p.us, c.ph);
            if (!good(fl(c.stop))) {   /* the point with the last good sample of this range stays its own */
                At l = p;
                prev(l);
                at += pointOf(l.us, c.ph) == at && good(fl(l.pos)) ? 1 : 0;
            }
            to = at < to ? at : to;
        }
        At   f;
        Note n  = window(c, c.up ? kUp : kBack, c.t0, to, &f);
        n.amps  = amps16(c.amps);
        n.volts = mvOf(a);
        n.scale = scaleOf(n.kind, cal);
        if (!c.up) {
            apply(n);
            return;
        }
        /* MID's first reading, and where it reads again behind its end, the last time, 80 to 675 us */
        n.began = (int16_t)-f.us;
        n.again = kNever;
        uint32_t out = 0u;
        At       again = {c.pos, 0};
        for (At p = {c.pos, 0}; before(p.pos, done) && p.us < 675 && !(c.stopped && !before(p.pos, c.stop)); next(p)) {
            const uint8_t g = fl(p.pos);
            if ((g & 7u) != 1u || !good(g)) {
                continue;
            }
            if (rawCode(p.pos) < kFloor) {
                out++;
                continue;
            }
            if (out >= 16u && p.us >= 80) {
                again   = p;
                n.again = (uint16_t)(p.us - f.us);
            }
            out = 0u;
        }
        if (n.again != kNever) {   /* where the swing lies best in the 12 us behind the edge, up to 2 us off */
            Mix m2;
            mixUp(m2, *e.tab, n.amps, n.volts, true);
            int64_t best = INT64_MAX;
            for (int32_t d = -8; d <= 8; d++) {
                int64_t s1 = 0, q1 = 0;
                int32_t k  = 0;
                for (At p = again; before(p.pos, done) && p.us < again.us + 14; next(p)) {
                    const uint8_t g = fl(p.pos);
                    const int32_t x = 4 * (p.us - again.us);
                    if ((g & 7u) != 1u || !good(g) || x < 8 || x >= 56 || code(p.pos) < kFloor) {
                        continue;
                    }
                    const Pt      one = {0, (uint32_t)rawCode(p.pos), 1u, 1u, false, p.pos};
                    const int32_t r   = (int32_t)((int64_t)naOf(one, &cal) * 64 / 1000) - swingAt(m2, x + d);
                    s1 += r;
                    q1 += (int64_t)r * r;
                    k++;
                }
                const int64_t left = k < 4 ? INT64_MAX : q1 - s1 * s1 / k;
                if (left < best) {
                    best  = left;
                    n.off = (int8_t)d;
                }
            }
        }
        apply(n);
    }

    void reset(uint32_t at)
    {
        s.scan    = at;
        s.horizon = at;
        s.came    = at;
        s.hint    = e.hints();
        s.range   = 3u;
        s.looking = 0u;
        s.cameKnown = 0u;
        s.n       = 0u;
        s.begun   = 1u;
    }

    /* A sample of another range: the change before it ends there. */
    void ends(uint32_t at)
    {
        for (uint32_t k = 0u; k < s.n; k++) {
            if (!s.q[k].stopped) {
                s.q[k].stopped = 1u;
                s.q[k].stop    = at;
            }
        }
    }

    void scanOn(uint32_t to)
    {
        for (; before(s.scan, to); s.scan++) {
            const uint8_t f = fl(s.scan), ch = f & 7u;
            if (ch > 2u) {
                continue;
            }
            if (s.range > 2u) {   /* the first: no change */
                if (good(f)) {
                    s.range = ch;
                }
                continue;
            }
            if (ch == s.range) {
                continue;
            }
            ends(s.scan);
            if (!good(f) || (ch < 2u && code(s.scan) < kFloor)) {
                continue;
            }
            const uint8_t was = s.range;
            change(s.scan, was, ch);
            s.range     = ch;
            s.came      = s.scan;
            s.cameKnown = 1u;
        }
    }

    /* done: the samples read so far. from: nothing before it is there. true: something may still come of what was seen. */
    bool run(uint32_t upTo, uint32_t from)
    {
        done = upTo;
        if (!s.begun || done - s.scan > kRingSafe || before(s.scan, from)) {
            reset(done);
            return false;
        }
        const bool     hand  = e.hand();
        const uint32_t reach = hand ? 1100u : 200u;   /* how far behind a change samples are changed */
        while (s.hint != e.hints()) {
            const uint32_t at = e.hintAt(s.hint);
            if (before(done, at)) {
                break;   /* not measured yet */
            }
            if (!s.looking) {
                /* from a little before it, the range as it is there */
                uint32_t p = at - 8u;
                if (before(s.scan, p)) {
                    uint8_t r = 3u;
                    for (uint32_t k = 1u; k < 64u && r > 2u; k++) {
                        r = good(fl(p - k)) && (fl(p - k) & 7u) <= 2u ? (uint8_t)(fl(p - k) & 7u) : 3u;
                    }
                    if (s.range != r && r <= 2u) {
                        s.range     = r;
                        s.cameKnown = 0u;
                    } else if (r <= 2u) {
                        s.cameKnown = 1u;
                    }
                    s.scan = p;
                }
                s.looking = 1u;
                s.hintTo  = at + 96u;
            }
            const uint32_t to = before(s.hintTo, done) ? s.hintTo : done;
            scanOn(to);
            if (to != s.hintTo) {
                break;
            }
            s.looking = 0u;
            s.hint++;
        }
        if (s.hint == e.hints() && before(s.scan + 64u, done)) {
            s.scan = done - 64u;   /* no change without a hint */
        }
        /* the range as the stream starts */
        for (uint32_t k = 1u; s.range > 2u && k < 8u && before(s.came + k, done); k++) {
            const uint8_t f = fl(done - k);
            if (good(f) && (f & 7u) <= 2u) {
                s.range     = f & 7u;
                s.came      = done - k;
                s.cameKnown = 1u;
            }
        }
        if (done - s.came > kRingSafe) {
            s.came = done - kRingSafe;
        }
        while (s.n != 0u && ripe(s.q[0])) {
            work(s.q[0]);
            for (uint32_t k = 1u; k < s.n; k++) {
                s.q[k - 1u] = s.q[k];
            }
            s.n--;
        }
        uint32_t h = done - reach;
        if (s.hint != e.hints()) {
            const uint32_t at = e.hintAt(s.hint) - reach;
            h = before(at, h) ? at : h;
        }
        for (uint32_t k = 0u; k < s.n; k++) {
            h = before(s.q[k].pos - kAhead, h) ? s.q[k].pos - kAhead : h;
        }
        s.horizon = before(s.horizon, h) ? h : s.horizon;
        return s.n != 0u || s.hint != e.hints();
    }

    /* Notes that lie in the frame from first on, oldest first, kNoteBytes each. */
    uint32_t notes(uint32_t first, uint8_t *out) const
    {
        const uint32_t have = s.written < kNotes ? s.written : kNotes;
        uint32_t       n    = 0u;
        for (uint32_t k = have; k != 0u && n < kPerFrame; k--) {
            const Note &m = s.note[(s.written - k) % kNotes];
            if (before(m.at, first + kFrame) && before(first, m.at + m.len)) {
                uint32_t paused = 0u;
                for (uint32_t p = m.at; before(p, first); p++) {
                    paused += ran(fl(p + 1u));
                }
                pack(m, first, paused, out + kNoteBytes * n);
                n++;
            }
        }
        return n;
    }
};

}  // namespace SwapLogic
