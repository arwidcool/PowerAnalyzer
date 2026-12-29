/*
 * board/CapCurrent.h - what the unit's own capacitor on OUT+ takes, for the samples of a stream frame: C dV/dt from the voltage samples
 * around it. PORTABLE: test/capcurrent_test.cpp runs it over raw records. After the web app's law (app/crates/pa-dsp/src/slope.rs), cut
 * down to what the V5F has time for; what is left with nothing connected is the same or less, REPORT-devcorr.md.
 * HARD RULE (owner 12-22): only a known cause is taken off. The current is never looked at, filtered, held or cut.
 *
 * The voltage samples go into bins of 40 us. The slope of a bin is that of a straight line through the bins around it, over the widest of
 * five windows that agrees with the narrower ones: 0.12 ms at an edge, 5.2 ms at rest. No line goes over a change of range, or from before a
 * marked start over it. In a move of the output C has parts that follow later. Between the middles of two bins the value is on a line.
 * LOW and MID at a steady voltage: nothing is taken off (owner 12-29).
 *
 * A frame is worked out once the next one and its move mark are there. The sums are exact integers, their ratios single precision: the file
 * is built for the FPU (tools/extra_flags.py), no interrupt runs in it. No divide and no root instruction (SoftDiv.h).
 * Units: voltage 1/16 code ("c16", 15.484 uV of OUT+), slopes c16 per bin, current 8 nA.
 */
#pragma once

#include <stdint.h>
#include <string.h>

#include "board_config.h"

namespace CapCurrent {

constexpr uint32_t kF         = 2048u;   /* samples in a frame */
constexpr uint32_t kBinUs     = 40u;
constexpr uint32_t kFrameBins = 58u;     /* of one frame at most: 2.05 ms and the pauses of the ADC */
constexpr uint32_t kList      = kFrameBins + 2u;   /* with the one before and the one after */
constexpr uint32_t kBack      = 65u;     /* bins a line reaches back */
constexpr uint32_t kBins      = kBack + 2u * kFrameBins;
constexpr uint32_t kOuts      = 5u;      /* frames kept: the sample ring is over an older one */
constexpr uint32_t kCuts      = 16u, kWalls = 8u;
constexpr int32_t  kNone      = INT32_MIN;
constexpr uint16_t kOff       = 0x8000u;   /* StreamCorr::Starts::kOff */
constexpr uint8_t  kDidBend = 1u, kDidCap = 2u;

/* What a frame came with. */
struct In {
    const uint16_t *code;   /* rings, index = sample & mask */
    const uint8_t  *flag;
    uint32_t        mask, first;
    int32_t         corrNa;   /* its mean correction without the user's reference; kNone: no current value */
    int32_t         capNf;
    uint16_t        startAt;   /* StreamCorr::Starts::in */
    bool            slope, move, known, fixed;   /* kSlopeFlag, kMoveFlag, kFlag, CFG_ACQ_LAG_FIXED */
};

/* What is taken off, for a frame. bend: added, nA at its first and last sample; between them two lines that keep its mean at 0. */
struct Out {
    uint32_t first;
    int32_t  bend[2];
    uint8_t  did, phase;     /* us from the start of the list's first bin to the first sample */
    uint8_t  n, shift;       /* bins with a value, 0: nothing to take off. A value is 8 nA << shift */
    uint8_t  endBin, endUs;  /* a switch-off: the last bin with a value, and only its first us. 255: none */
    uint8_t  join[8];        /* bit k: from the middle of bin k to that of k + 1 the value lies on a line. Else it steps between them */
    uint8_t  v[3u * kList];
};

/* ---- numbers */

#if defined(_MSC_VER)
#define __attribute__(x)
#endif
#if defined(_MSC_VER)
#include <intrin.h>
inline uint32_t ctz(uint32_t v) { unsigned long i; return _BitScanForward(&i, v) ? i : 32u; }
#else
inline uint32_t ctz(uint32_t v) { return (uint32_t)__builtin_ctz(v); }
#endif
union Bits { float f; uint32_t u; };
/* 1 / x for x > 0, to 1e-7 of it */
inline __attribute__((always_inline)) float inv(float x)
{
    Bits b;
    b.f = x;
    b.u = 0x7EF311C7u - b.u;
    b.f = b.f * (2.0f - x * b.f);
    b.f = b.f * (2.0f - x * b.f);
    return b.f * (2.0f - x * b.f);
}
inline __attribute__((always_inline)) float real(int64_t v) { return (float)(int32_t)(v >> 32) * 4294967296.0f + (float)(uint32_t)v; }

/* ---- the law (slope.rs has where each figure comes from) */

constexpr double kC16V = CFG_VREF_UV * 1e-6 / 65536.0 / (CFG_DIV_LDO_VOLT_PPM * 1e-6) / 16.0;   /* V per c16 */
constexpr int32_t c16(double v) { return (int32_t)(v / kC16V + 0.5); }
constexpr float   slopeOf(double vps) { return (float)(vps * (kBinUs * 1e-6) / kC16V); }
constexpr float   perV(double x) { return (float)(x * kC16V); }

inline constexpr uint8_t kHalf[] = {1u, 3u, 6u, 16u, 64u};   /* bins to each side */
constexpr uint32_t kWins  = sizeof(kHalf);
constexpr int32_t  kMin   = 3;
constexpr int32_t  kEarly = 75;     /* us a move starts before its mark, as seen on OUT+ */
constexpr int32_t  kOffUs = 300;    /* a switch-off: so long LOW reads what the capacitor gives */
constexpr int32_t  kAfter = 2500;   /* bins behind a move in which the later parts count, 0.1 s */

struct Engine {
    struct Frame {
        uint32_t bin;          /* that of its first point: the last one of the frame before */
        uint32_t last, shut;   /* the bin of its last sample, and of the point before that one: the last that is whole */
        int32_t  corr, capNf;
        uint32_t first;
        uint8_t  phase;        /* us from the start of bin to the first sample */
        bool     slope, move, off, high, known, have;
    };
    struct Cut { uint32_t a, b; bool coarser; };
    struct Wall { uint32_t from, to, bin; bool high; };   /* a change to a coarser range: the last sample before, the first one after, the bin of the first */
    struct Win { int32_t l, r, s0, s1, s2, s3; int64_t s4; };

    uint32_t at, len, head;    /* the first bin kept, how many, and its place in v */
    uint32_t bin, phase;       /* time: the bin of the next sample, and its us in it */
    uint32_t v[kBins];         /* sum of c16 << 4 | count */
    Frame    f[2];             /* the one that waits, and the newest */
    int32_t  corrWas;          /* of the frame before f[0] */
    uint32_t next;             /* the sample the next frame starts at */
    uint32_t openV, openBin;   /* a voltage in the point that a frame ends in: it counts with the next frame, as in the web app. 0: none */
    uint8_t  read, okRange;    /* the range read now, and that of the newest current with a value. 3: none */
    uint32_t okLast, okBin;    /* that one: the sample and its bin */
    bool     run, hasStart, own, on, hasPrev;
    uint8_t  nCut, nWall;
    Cut      cut[kCuts];
    Wall     wall[kWalls];
    uint32_t startBin, startUs;
    uint32_t ownNext, ownEnd;  /* the later parts of a move: the first bin not counted yet, and the last one of the move */
    float    ownFrom, late[2], lateIs[2];
    float    level;            /* square of the noise of one sample, c16: its mean over the frames since the last move */
    uint8_t  levelN;
    float    prev;             /* the value of the bin before the one a frame ends in */
    float    s[kList];
    Out      out[kOuts];

    void reset()
    {
        memset(this, 0, sizeof(*this));
        corrWas = kNone;
        read = okRange = 3u;
    }

    const Out *find(uint32_t first) const
    {
        const Out &o = out[(first / kF) % kOuts];
        return o.did != 0u && o.first == first ? &o : nullptr;
    }

    /* The next frame, all of its samples and marks are there. Works out the one before it. */
    void put(const In &in)
    {
        if (!run || in.first != next) {
            reset();
            run = true;
        }
        next = in.first + kF;
        f[0] = f[1];
        take(in);
        if (f[0].have) {
            work(in);
        }
    }

private:
    uint32_t slot(int32_t k) const { const uint32_t i = head + (uint32_t)k; return v[i >= kBins ? i - kBins : i]; }
    int32_t  rel(uint32_t b) const { return (int32_t)(b - at); }

    static uint32_t ran(uint8_t fl) { return ((fl >> 5) & 6u) | ((fl >> 3) & 1u); }
    /* us the clock ran on before sample k of a frame: after a 7 the rest is in the samples right behind it */
    static uint32_t pause(const uint8_t *fl, uint32_t k)
    {
        if (k != 0u && ran(fl[k - 1u]) == 7u) {
            return 0u;
        }
        uint32_t us = ran(fl[k]);
        for (uint32_t j = k; ran(fl[j]) == 7u && j + 1u < kF;) {
            us += ran(fl[++j]);
        }
        return us;
    }

    /* What LOW near its upper end adds to a reading of OUT+, c16 (lift.rs LEAN) */
    static uint32_t lean(uint32_t low, uint32_t volt)
    {
        constexpr uint16_t kAt[6] = {32291u, 40364u, 44400u, 48436u, 52473u, 60546u}, kBy[6] = {202u, 3632u, 4238u, 5247u, 5529u, 2664u}, kFrom = 49547u;
        if (low <= kFrom || volt <= kAt[0]) {
            return 0u;
        }
        uint32_t i = 0u;
        while (i < 4u && kAt[i + 1u] <= volt) {
            i++;
        }
        const float u = (float)(volt - kAt[i]) * inv((float)(kAt[i + 1u] - kAt[i]));
        return ((uint32_t)((float)kBy[i] + (u < 1.0f ? u : 1.0f) * (float)((int32_t)kBy[i + 1u] - (int32_t)kBy[i])) * (low - kFrom)) >> 16;
    }
    /* OUT+ of sample k, c16 */
    uint32_t volts(const uint16_t *c, const uint8_t *fl, uint32_t k, bool leans) const
    {
        const uint32_t p = leans && k != 0u && (fl[k - 1u] & 0x37u) == 0u ? c[k - 1u] : 0u;
        return ((uint32_t)c[k] << 4) - (p > 49000u ? lean(k > 1u && (fl[k - 2u] & 0x37u) == 0u ? (p + c[k - 2u]) >> 1 : p, c[k]) : 0u);
    }

    void addVolt(uint32_t sum, uint32_t b)   /* c16 << 4 and their count */
    {
        for (; rel(b) >= (int32_t)len; len++) {
            if (len == kBins) {   /* cannot be: a frame has at most kFrameBins */
                at++;
                len--;
                head = head + 1u == kBins ? 0u : head + 1u;
            }
            const uint32_t i = head + len;
            v[i >= kBins ? i - kBins : i] = 0u;
        }
        const uint32_t i = head + (b - at);
        v[i >= kBins ? i - kBins : i] += sum;
    }

    static bool atEnd(uint32_t ch, uint32_t code) { return ch != 2u && code < 107u; }

    void take(const In &in);
    void addCut(const Cut &c)
    {
        if (nCut == kCuts) {
            memmove(cut, cut + 1, sizeof(cut) - sizeof(cut[0]));
            nCut--;
        }
        cut[nCut++] = c;
    }
    bool  loaded(const In &in, const Wall &q) const;
    float noise() const;

    /* The lines of one frame. */
    struct Lines {
        Win     win[kWins];
        int32_t v0, x0, n;
        int32_t start;   /* bin, or -1 */
        bool    moving;
    };
    /* One bin in (sign 1) or out of a window */
    inline __attribute__((always_inline)) void bring(const Lines &a, Win &q, int32_t k, int32_t sign) const
    {
        const uint32_t b = slot(k);
        const int32_t  n = (int32_t)(b & 15u), x = k - a.x0, c = n * sign, y = ((int32_t)(b >> 4) - a.v0 * n) * sign, cx = c * x;
        q.s0 += c;
        q.s1 += cx;
        q.s2 += y;
        q.s3 += cx * x;
        q.s4 += (int64_t)y * x;
    }
    void  slide(const Lines &a, Win &q, int32_t l, int32_t r) const;
    float line(Lines &a, int32_t i, float noise2) const;
    float amps(float g, float volt, float cap) const;
    void  later(float g);
    void  work(const In &in);
    void  forget(uint32_t last);
};

inline void Engine::take(const In &in)
{
    const uint32_t base = in.first & in.mask;
    const uint16_t *const c  = in.code + base;   /* a frame never wraps the ring */
    const uint8_t *const  fl = in.flag + base;
    const uint32_t startK = ((in.startAt & 0x7FFFu) - 1u) < kF ? (in.startAt & 0x7FFFu) - 1u : kF;
    const bool     off = (in.startAt & kOff) != 0u, value = in.known && in.corrNa != kNone && !in.fixed;
    Frame         &q   = f[1];
    if (len == 0u) {
        at = bin;
    }
    q         = {bin, 0u, 0u, in.known ? in.corrNa : kNone, in.capNf, in.first, 0u, in.slope, in.move, off && startK < kF, false, in.known, true};
    okRange   = in.fixed ? (uint8_t)3u : okRange;
    if (openV != 0u) {
        addVolt((openV << 4) + 1u, openBin);
    }
    openV          = 0u;
    uint32_t point = 0u;   /* of the voltage that waits */
    for (uint32_t k = 0u; k < kF;) {
        if ((k & 3u) == 0u && k != 0u && read < 3u && (okRange == read || !value)) {
            const uint32_t to = (startK < kF - 4u ? startK : kF - 4u) & ~3u, was = k, plain = read * 0x01010101u, turn = 3u ^ read;
            const bool     leans = read == 0u && !in.fixed;
            uint32_t       sum = 0u;   /* of the bin at hand */
            for (; k < to; k += 4u) {   /* nothing but good samples of the range read, without a pause, and one or two voltages in four */
                const uint32_t w4 = ((const uint32_t *)(const void *)fl)[k >> 2];   /* the ring is aligned */
                uint32_t       m  = w4 & (w4 >> 1) & 0x01010101u;
                if (w4 != (plain ^ m * turn)) {
                    break;
                }
                for (; m != 0u; m &= m - 1u) {
                    const uint32_t j = ctz(m) >> 3, i = k + j;
                    if (phase + j >= kBinUs && sum != 0u) {
                        addVolt(sum, bin);
                        sum = 0u;
                    }
                    const uint32_t x = leans && c[i - 1u] > 49000u ? volts(c, fl, i, true) : (uint32_t)c[i] << 4;
                    if (phase + j >= kBinUs) {
                        addVolt((x << 4) + 1u, bin + 1u);
                    } else {
                        sum += (x << 4) + 1u;
                    }
                }
                phase += 4u;
                if (phase >= kBinUs) {
                    if (sum != 0u) {
                        addVolt(sum, bin);
                        sum = 0u;
                    }
                    phase -= kBinUs;
                    bin++;
                }
            }
            if (sum != 0u) {
                addVolt(sum, bin);
            }
            if (k != was && value) {
                okLast = in.first + k - 1u;
                okBin  = phase == 0u ? bin - 1u : bin;
            }
        }
        for (phase += pause(fl, k); phase >= kBinUs; phase -= kBinUs) {
            bin++;
        }
        if (k == 0u) {
            q.bin   = f[0].have ? f[0].last : bin;   /* the point the frame before ended in goes on here: with its bin */
            q.phase = (uint8_t)(phase + (bin - q.bin) * kBinUs);
        }
        if (k == startK) {
            const int32_t us = (int32_t)phase - (off ? 0 : kEarly);
            startBin = bin - (uint32_t)((us < -(int32_t)kBinUs ? 2 : us < 0 ? 1 : 0));
            startUs  = (uint32_t)us + (bin - startBin) * kBinUs;
            hasStart = true;
        }
        const uint32_t ch   = fl[k] & 7u;
        const bool     good = (fl[k] & 0x30u) == 0u;
        q.high = q.high || ch == 2u;
        if (ch == 3u && good) {
            const uint32_t x = volts(c, fl, k, read == 0u && !in.fixed);
            if (k < kF - 3u) {
                addVolt((x << 4) + 1u, bin);
            } else {
                openV   = x;
                openBin = bin;
                point   = phase * 2u / 5u;
            }
        } else if (ch < 3u && good) {
            read = (uint8_t)ch;
            if (value && !atEnd(ch, c[k])) {
                if (okRange != ch && okRange != 3u) {   /* a change of range. The old one's end can have lain under what it reads: nothing to take off there */
                    if (ch < okRange) {
                        addCut({okBin, bin, false});
                    } else {
                        if (nWall == kWalls) {
                            memmove(wall, wall + 1, sizeof(wall) - sizeof(wall[0]));
                            nWall--;
                        }
                        wall[nWall++] = {okLast, in.first + k, okBin, ch == 2u};
                    }
                }
                okRange = (uint8_t)ch;
                okLast  = in.first + k;
                okBin   = bin;
            }
        }
        if (k == kF - 1u) {
            q.last = bin;
            q.shut = phase * 2u / 5u == 0u ? bin - 1u : bin;
            if (openV != 0u && (openBin != bin || point != phase * 2u / 5u)) {
                addVolt((openV << 4) + 1u, openBin);
                openV = 0u;
            }
        }
        phase++;
        bin += phase >= kBinUs ? 1u : 0u;
        phase -= phase >= kBinUs ? kBinUs : 0u;
        k++;
    }
    q.high = q.high || read == 2u;
}

/* A load made this change to a coarser range, not a move of the output ahead: OUT+ is up by 6 mV at the first samples. Into HIGH always */
inline bool Engine::loaded(const In &in, const Wall &q) const
{
    uint32_t sum[2] = {}, n[2] = {};
    for (uint32_t k = q.from - 62u; k != q.to + 10u && (int32_t)(k - next) < 0; k++) {
        if ((in.flag[k & in.mask] & 0x37u) == 3u) {
            const uint32_t h = (int32_t)(k - q.to) >= 0 ? 1u : 0u;
            if (h != 0u || (int32_t)(k - q.from) < 0) {
                sum[h] += in.code[k & in.mask];
                n[h]++;
            }
        }
    }
    if (n[0] < 8u) {
        return false;
    }
    return q.high || (n[1] >= 2u && (float)sum[1] * inv((float)n[1]) - (float)sum[0] * inv((float)n[0]) >= (float)(6e-3 / kC16V / 16.0));
}

/* Square of the noise of one voltage sample, c16: how far each bin of the newest frame lies off the middle of its neighbours. The median, to 1/4 octave */
inline float Engine::noise() const
{
    uint8_t  hist[128] = {};
    uint32_t all = 0u, a = 0u, b = 0u;
    for (int32_t k = (int32_t)len > (int32_t)kFrameBins ? (int32_t)(len - kFrameBins) : 0; k < (int32_t)len; k++) {
        const uint32_t c = slot(k), na = a & 15u, nb = b & 15u, nc = c & 15u;
        if (na != 0u && nb != 0u && nc != 0u) {
            const float wa = inv((float)na), wb = inv((float)nb), wc = inv((float)nc);
            const float d = (float)(a >> 4) * wa - 2.0f * (float)(b >> 4) * wb + (float)(c >> 4) * wc;
            Bits        t;
            t.f = d * d * inv(wa + 4.0f * wb + wc) + 0.0625f;   /* from 2^-4 on */
            hist[((t.u - 0x3D800000u) >> 21) & 127u]++;
            all++;
        }
        a = b;
        b = c;
    }
    if (all == 0u) {
        return (float)(1e-3 / kC16V * (1e-3 / kC16V));
    }
    uint32_t want = all / 2u, i = 0u;
    for (; want >= hist[i]; i++) {
        want -= hist[i];
    }
    Bits t;
    t.u = (i << 21) + 0x3D900000u;   /* the middle of the step */
    t.f = (t.f - 0.0625f) * (float)(1.0 / (0.6745 * 0.6745));
    constexpr float kLeast = (float)(1e-4 / kC16V * (1e-4 / kC16V));
    return t.f < kLeast ? kLeast : t.f;
}

inline void Engine::slide(const Lines &a, Win &q, int32_t l, int32_t r) const
{
    if (l >= q.r || r <= q.l) {
        q = {l, l, 0, 0, 0, 0, 0};
    }
    for (; q.l > l;) {
        q.l--;
        bring(a, q, q.l, 1);
    }
    for (; q.r < r; q.r++) {
        bring(a, q, q.r, 1);
    }
    for (; q.l < l; q.l++) {
        bring(a, q, q.l, -1);
    }
    for (; q.r > r;) {
        q.r--;
        bring(a, q, q.r, -1);
    }
}

/* c16 a bin. noise2: c16, squared */
inline float Engine::line(Lines &a, int32_t i, float noise2) const
{
    int32_t lo = 0, hi = a.n;
    for (uint32_t k = 0u; k < nCut; k++) {   /* the stretch around it without a change of range. The bin of a change holds both sides: left out */
        const Cut &c = cut[k];
        if (rel(c.b) < 0 || (a.moving && c.coarser)) {
            continue;
        }
        if (i <= rel(c.a)) {
            hi = rel(c.a) < hi ? rel(c.a) : hi;
        } else {
            lo = rel(c.b) + 1 > lo ? rel(c.b) + 1 : lo;
        }
    }
    if (i < a.start) {   /* what was before the start of a move never looks over it */
        hi = a.start < hi ? a.start : hi;
    }
    float seen[kWins], far[kWins], got = 0.0f;
    for (uint32_t h = 0u, n = 0u; h < kWins; h++) {
        int32_t l = i - kHalf[h], r = i + kHalf[h] + 1;
        l = l < lo ? lo : l;
        r = r > hi ? hi : r;
        if (r - l < kMin) {   /* at an end: the nearest bins there are */
            r = r < l + kMin ? (l + kMin < hi ? l + kMin : hi) : r;
            l = l > r - kMin ? (r - kMin > lo ? r - kMin : lo) : l;
            if (r - l < kMin) {
                break;   /* too short between two changes: nothing is known */
            }
        }
        Win &q = a.win[h];
        slide(a, q, l, r);
        const int64_t d = (int64_t)q.s0 * q.s3 - (int64_t)q.s1 * q.s1;
        if (d <= q.s0) {
            continue;
        }
        const float den = inv(real(d)), y = real((int64_t)q.s0 * q.s4 - (int64_t)q.s1 * q.s2) * den, e = 36.0f * noise2 * (float)q.s0 * den;
        for (uint32_t k = 0u; k < n; k++) {
            const float z = y - seen[k];
            if (z * z > far[k] + e) {
                return got;   /* a wider one does not agree */
            }
        }
        seen[n]  = y;
        far[n++] = e;
        got      = y;
    }
    return got;
}

/* 8 nA: slope g, OUT+ in c16, and in a move what its later parts see */
inline float Engine::amps(float g, float volt, float cap) const
{
    constexpr float kClear = slopeOf(20.0), kPerFull = 1.0f / slopeOf(1.0);
    float           a = 1.0092f + perV(0.00119) * volt, b = 0.0964f, c = lateIs[1] < 0.0f ? -0.0064f + perV(0.00043) * volt : 0.0106f - perV(0.00157) * volt;
    if (!own) {
        const float x = -g * kPerFull;
        return 1.056f * (1.0f - perV(0.011) * volt * (x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x)) * g * cap;
    }
    if (g > kClear || (g >= -kClear && lateIs[1] > 0.0f)) {
        a = 1.00663f + perV(0.00207) * volt - perV(0.00092) * ownFrom;
        b = 0.0939f;
        c = 0.0028f - perV(0.00045) * volt;
    }
    return (a * g + b * lateIs[0] + c * lateIs[1]) * cap;
}

inline void Engine::later(float g)   /* one bin of the later parts */
{
    constexpr float kStep[2] = {0.1248266f, 0.00399201f};   /* 1 - exp(-40 us / 0.3 ms), ... 10 ms */
    for (uint32_t k = 0u; k < 2u; k++) {
        const float was = late[k];
        late[k]   = was + (g - was) * kStep[k];
        lateIs[k] = (was + late[k]) * 0.5f;
    }
}

inline void Engine::forget(uint32_t last)
{
    for (; len != 0u && (int32_t)(last + 1u - at) > (int32_t)kBack; len--) {
        at++;
        head = head + 1u == kBins ? 0u : head + 1u;
    }
    uint32_t n = 0u;
    for (uint32_t k = 0u; k < nCut; k++) {
        if (rel(cut[k].b) >= 0) {
            cut[n++] = cut[k];
        }
    }
    nCut     = (uint8_t)n;
    hasStart = hasStart && rel(startBin) >= 0;
}

inline void Engine::work(const In &in)
{
    const Frame &q = f[0];
    Out         &o = out[(q.first / kF) % kOuts];
    memset(&o, 0, sizeof(o));
    o.first  = q.first;
    o.phase  = (uint8_t)(q.phase + kBinUs);   /* the list starts a bin sooner */
    o.endBin = 255u;
    o.did    = q.known ? kDidBend | kDidCap : 0u;
    if (q.known && (q.slope || q.off) && q.corr != kNone && corrWas != kNone && f[1].corr != kNone) {
        o.bend[0] = (corrWas - q.corr) / 2;
        o.bend[1] = (f[1].corr - q.corr) / 2;
    }
    corrWas    = q.corr;
    uint32_t k = 0u;
    for (uint32_t j = 0u; j < nWall; j++) {   /* the lines end at a change that a load made. The newest ones wait for their first samples */
        if ((int32_t)(next - wall[j].to) < 10) {
            wall[k++] = wall[j];
        } else if (!wall[j].high && (q.move || f[1].move)) {   /* a rise starts with this change: LOW's last samples have nothing of it */
            addCut({wall[j].bin, wall[j].bin, false});
        } else if (loaded(in, wall[j])) {
            addCut({wall[j].bin, wall[j].bin, true});
        }
    }
    nWall                = (uint8_t)k;
    const bool closing   = !q.slope && q.off;   /* a switch-off: its first 0.3 ms only */
    const bool moving    = q.move || f[1].move;
    const bool had       = hasPrev;
    hasPrev              = false;
    own                  = own && (moving || (int32_t)(q.bin - ownEnd) <= kAfter);
    if (!q.known || (!q.slope && !closing) || q.capNf <= 0 || (!moving && !own && !q.high && !closing)) {   /* LOW and MID at a steady voltage: as measured */
        level  = moving ? 0.0f : level;
        levelN = moving ? (uint8_t)0u : levelN;
        on     = moving;
        forget(q.shut);
        return;
    }
    float now = noise();
    if (moving) {
        levelN = 0u;
        level  = 0.0f;
    } else {
        levelN = levelN < 128u ? (uint8_t)(levelN + 1u) : levelN;
        level += (now - level) * inv((float)levelN);
        now = level > now ? level : now;
    }
    Lines a;
    memset(a.win, 0, sizeof(a.win));
    a.n      = (int32_t)len;
    a.x0     = a.n / 2;
    a.start  = hasStart ? rel(startBin) : -1;
    a.moving = moving;
    int32_t k0 = 0;
    while (k0 + 1 < a.n && (slot(k0) & 15u) == 0u) {
        k0++;
    }
    float volt = (float)(slot(k0) >> 4) * inv((float)((slot(k0) & 15u) + ((slot(k0) & 15u) == 0u)));
    a.v0       = (int32_t)volt;
    const int32_t first = rel(q.bin), last = rel(q.last) < first + (int32_t)kFrameBins - 1 ? rel(q.last) : first + (int32_t)kFrameBins - 1;
    if (moving) {
        if (!own) {
            own     = true;
            ownNext = q.bin;
            late[0] = late[1] = lateIs[0] = lateIs[1] = 0.0f;
            on      = false;
        }
        const uint32_t b = slot(first);
        ownEnd  = q.last;
        ownFrom = !on && (b & 15u) != 0u ? (float)(b >> 4) * inv((float)(b & 15u)) : ownFrom;
    }
    on = moving;
    for (; own && (int32_t)(q.bin - ownNext) > 0; ownNext++) {
        later(0.0f);
    }
    const float   cap  = (float)(kC16V / (kBinUs * 1e-6) / 8.0) * (float)q.capNf;   /* c16 a bin to 8 nA: nF x V/s is nA */
    const int32_t stop = closing && hasStart ? rel(startBin) * (int32_t)kBinUs + (int32_t)startUs + kOffUs : INT32_MAX;   /* us */
    float         top  = 0.0f;
    uint32_t      n    = 1u;
    s[0] = had ? prev : 0.0f;
    for (int32_t i = first; i <= last + 1; i++, n++) {
        const uint32_t b = i < a.n ? slot(i) : 0u;
        volt             = (b & 15u) != 0u ? (float)(b >> 4) * inv((float)(b & 15u)) : volt;
        const float g = i < a.n ? line(a, i, now) : 0.0f, k1 = late[0], k2 = late[1];
        const bool  whole = (int32_t)(q.shut - (at + (uint32_t)i)) >= 0, count = own && (int32_t)(at + (uint32_t)i - ownNext) >= 0;
        if (count) {
            later(g);
            ownNext = whole ? at + (uint32_t)i + 1u : ownNext;
        }
        float x = i < a.n ? amps(g, volt, cap) : s[n - 1u];
        if (count && !whole && i <= last) {   /* a bin that goes on in the next frame is counted there. The one behind it is only the end of a line */
            late[0] = k1;
            late[1] = k2;
        }
        if (stop - i * (int32_t)kBinUs < (int32_t)kBinUs) {   /* the switch-off's 0.3 ms end in this bin, or did */
            const int32_t us = stop - i * (int32_t)kBinUs;
            o.endBin = us > 0 ? (uint8_t)n : o.endBin;
            o.endUs  = us > 0 ? (uint8_t)us : o.endUs;
            x        = us > 0 ? x : 0.0f;
        }
        s[n]            = x;
        const float mag = x < 0.0f ? -x : x;
        top             = mag > top ? mag : top;
        prev            = i == last - 1 ? x : prev;
        o.join[n >> 3] |= (uint8_t)(1u << (n & 7u));
    }
    hasPrev   = last > first;
    o.join[0] = (uint8_t)(o.join[0] | (had ? 1u : 0u));
    for (uint32_t j = 0u; j < nCut; j++) {   /* no line over a change */
        const int32_t i = rel(cut[j].a) - first + 1;
        if (i >= 0 && i < (int32_t)n && !(moving && cut[j].coarser)) {
            o.join[i >> 3] &= (uint8_t)~(1u << (i & 7));
        }
    }
    const float was = s[0] < 0.0f ? -s[0] : s[0];
    top             = was > top ? was : top;
    float unit = 1.0f;
    for (; top * unit > 8388606.0f && o.shift < 24u; o.shift++) {
        unit *= 0.5f;
    }
    for (uint32_t j = 0u; j < n; j++) {
        const float   y = s[j] * unit;
        const int32_t x = (int32_t)(y + (y < 0.0f ? -0.5f : 0.5f));
        o.v[3u * j]      = (uint8_t)x;
        o.v[3u * j + 1u] = (uint8_t)(x >> 8);
        o.v[3u * j + 2u] = (uint8_t)(x >> 16);
    }
    o.n = (uint8_t)n;
    forget(q.shut);
}

}  // namespace CapCurrent
