/*
 * board/CapCurrent.h - what the unit's own capacitor on OUT+ takes, for the samples of a stream frame: C dV/dt from the voltage samples
 * around it. PORTABLE: test/capcurrent_test.cpp runs it over raw records. The law is the web app's (app/crates/pa-dsp/src/slope.rs).
 * HARD RULE (owner 12-22): only a known cause is taken off. The current is never looked at, filtered, held or cut.
 *
 * The voltage samples go into bins of 20 us. The slope of a bin is that of a straight line through the bins around it, over the widest
 * window that agrees with the narrower ones: 100 us at an edge, 7.7 ms at rest. No line goes over a change of range. In a move of the output
 * C has parts that follow later. From a marked start on OUT+ is a curve: cube of the time in a fall, square at a switch-off, both in a rise.
 * LOW and MID at a steady voltage: nothing is taken off (owner 12-29).
 *
 * A frame is worked out once the next one and its move mark are there. The sums are exact integers, only their ratios are single precision:
 * the file is built for the FPU (tools/extra_flags.py), its one caller calls no library and no interrupt runs in it. No divide and no
 * root instruction (SoftDiv.h). Units: voltage 1/16 code ("c16", 15.484 uV of OUT+), slopes c16 per bin, current 8 nA.
 */
#pragma once

#include <stdint.h>
#include <string.h>

#include "board_config.h"
#include "pa_cold.h"

namespace CapCurrent {

constexpr uint32_t kF         = 2048u;   /* samples in a frame */
constexpr uint32_t kBinUs     = 20u;
constexpr uint32_t kBack      = 256u;    /* bins a line reaches back */
constexpr uint32_t kFrameBins = 116u;    /* of one frame at most: 2.05 ms and the pauses of the ADC */
constexpr uint32_t kBins      = kBack + 2u * kFrameBins;
constexpr uint32_t kOuts      = 5u;      /* frames kept: the sample ring is over an older one */
constexpr uint32_t kCuts      = 40u, kWalls = 12u, kEnds = 3u;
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
    bool            slope, move, known, fixed, timed;   /* kSlopeFlag, kMoveFlag, kFlag, CFG_ACQ_LAG_FIXED, kRiseTimed */
};

/* What is taken off, for a frame. bend: added, nA at its first and last sample; between them two lines that keep its mean at 0. */
struct Out {
    uint32_t first;
    int32_t  bend[2];
    uint8_t  did, phase;   /* us from the start of the first bin to the first sample */
    uint8_t  n, shift;     /* bins with a value, 0: nothing to take off. A value is 8 nA << shift */
    uint8_t  curve[2];     /* first and last bin in which the values lie on a line from bin to bin. None: 255, 0 */
    uint8_t  ends;
    struct End { uint8_t bin, us, v[3]; } end[kEnds];   /* the samples of this bin in its first us take v */
    uint8_t  v[3u * kFrameBins];
};

/* ---- numbers */

#if defined(_MSC_VER)
#define __attribute__(x)
#endif
union Bits { float f; uint32_t u; };
/* 1 / x for x > 0, to 1e-7 of it */
inline __attribute__((always_inline)) float inv(float x)
{
    Bits b;
    b.f = x;
    b.u = 0x7EF311C7u - b.u;
    for (uint32_t k = 0u; k < 3u; k++) {
        b.f = b.f * (2.0f - x * b.f);
    }
    return b.f;
}
inline float root(float x)   /* x > 0 */
{
    Bits b;
    b.f = x;
    b.u = 0x5F375A86u - (b.u >> 1);
    for (uint32_t k = 0u; k < 3u; k++) {
        b.f = b.f * (1.5f - 0.5f * x * b.f * b.f);
    }
    return x * b.f;
}
inline float real(int64_t v) { return (float)(int32_t)(v >> 32) * 4294967296.0f + (float)(uint32_t)v; }

/* ---- the law (slope.rs has where each figure comes from) */

constexpr double kC16V = CFG_VREF_UV * 1e-6 / 65536.0 / (CFG_DIV_LDO_VOLT_PPM * 1e-6) / 16.0;   /* V per c16 */
constexpr int32_t c16(double v) { return (int32_t)(v / kC16V + 0.5); }
constexpr float   slopeOf(double vps) { return (float)(vps * (kBinUs * 1e-6) / kC16V); }
constexpr float   perV(double x) { return (float)(x * kC16V); }

constexpr int32_t kHalf[8] = {2, 4, 8, 16, 32, 64, 128, 256};
constexpr int32_t kAhead = 128, kMin = 5;
constexpr int32_t kRest = 150, kRestMin = 40;              /* bins before a start */
constexpr int32_t kCube = 62, kSquare = 15;                /* bins of the curve of a fall, of a switch-off */
constexpr int32_t kEarly = 30;                             /* points the curve of a fall starts before the mark */
constexpr int32_t kUpFrom = 80, kUpBins = 150, kUpLeast = 60, kUpEnd = 20;
constexpr int32_t kAfter = 5000;                           /* bins behind a move in which the later parts count */

struct Engine {
    struct Frame {
        uint32_t first, bin;   /* its first sample, and the bin of that */
        uint32_t last, shut;   /* the bin of its last sample, and of the point before that one: the last that is whole */
        int32_t  corr, capNf;
        uint16_t off;          /* sample of a switch-off, from 1 */
        uint8_t  phase;
        bool     slope, move, high, known, have;
    };
    struct Cut { uint32_t a, b; bool coarser; };
    /* A change to a coarser range: its last sample before and first after, their bins; what OUT+ says of it */
    struct Wall { uint32_t from, to, bin; uint8_t us; bool high, loaded, seen, cut; };
    struct Win { int32_t l, r, s0, s1, s2, s3; int64_t s4; };

    /* time: the bin and its us of the next sample */
    uint32_t at, len, head;    /* the first bin kept, how many, and its place in v */
    uint32_t bin, phase;
    uint32_t v[kBins];         /* sum of c16 << 4 | count */
    Frame    f[2];             /* the one that waits, and the newest */
    int32_t  corrWas;          /* of the frame before f[0] */
    uint8_t  read, okRange;    /* the range read now, and that of the newest current with a value. 3: none */
    bool     run;
    uint32_t next;             /* the sample the next frame starts at */
    uint32_t openV, openBin;   /* a voltage in the point that a frame ends in: it counts with the next frame, as in the web app. 0: none */
    uint8_t  nCut, nWall;
    Cut      cut[kCuts];
    Wall     wall[kWalls];
    /* a marked start: bin and point in it */
    bool     hasStart, startOff, hasRise, hasKink;
    uint32_t startBin, riseBin, kinkBin;
    uint8_t  startPt, risePt;
    int32_t  calm;             /* LOW ahead of a timed start, code x 16; kNone: not at rest */
    uint32_t markAt;
    bool     marked;
    /* the later parts of a move */
    bool     own, on;
    uint32_t ownNext, ownEnd;
    float    ownFrom;          /* c16 */
    float    late[2], lateIs[2];
    float    level;            /* noise of one sample, c16: its mean over the frames since the last move */
    uint8_t  levelN;
    union {
        uint16_t hist[128];
        float    s[kFrameBins];
    } w;
    Out      out[kOuts];

    void reset() { memset(this, 0, sizeof(*this)); corrWas = kNone; read = okRange = 3u; }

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
            work();
        }
    }

private:
    uint32_t &slot(uint32_t k) { const uint32_t i = head + k; return v[i >= kBins ? i - kBins : i]; }
    int32_t   rel(uint32_t b) const { return (int32_t)(b - at); }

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
    void step(uint32_t us)
    {
        for (phase += us; phase >= kBinUs; phase -= kBinUs) {
            bin++;
        }
    }

    /* What LOW near its upper end adds to a reading of OUT+, c16 (lift.rs LEAN) */
    static uint32_t lean(uint32_t low, uint32_t volt)
    {
        constexpr uint32_t kAt[6] = {32291u, 40364u, 44400u, 48436u, 52473u, 60546u}, kBy[6] = {202u, 3632u, 4238u, 5247u, 5529u, 2664u}, kFrom = 49547u;
        if (low <= kFrom || volt <= kAt[0]) {
            return 0u;
        }
        uint32_t i = 0u;
        while (i < 4u && kAt[i + 1u] <= volt) {
            i++;
        }
        const uint32_t d = volt - kAt[i], w1 = kAt[i + 1u] - kAt[i], u = d < w1 ? d : w1;
        const int32_t  by = (int32_t)kBy[i] + ((int32_t)kBy[i + 1u] - (int32_t)kBy[i]) * (int32_t)u / (int32_t)w1;
        return ((uint32_t)by * (low - kFrom)) >> 16;
    }

    void addVolt(uint32_t c, uint32_t b)
    {
        while (rel(b) >= (int32_t)len) {
            if (len == kBins) {   /* cannot be: a frame has at most kFrameBins */
                at++;
                len--;
                head = head + 1u == kBins ? 0u : head + 1u;
            }
            slot(len++) = 0u;
        }
        if (rel(b) >= 0) {
            slot((uint32_t)rel(b)) += (c << 4) + 1u;
        }
    }

    static uint8_t usOf(uint32_t pt) { return (uint8_t)((5u * pt + 6u) / 2u); }   /* the end of a point of a bin */

    static bool atEnd(uint32_t ch, uint32_t code) { return ch != 2u && code < 107u; }

    void take(const In &in)
    {
        const uint32_t base = in.first & in.mask;
        const uint16_t *const c  = in.code + base;   /* a frame never wraps the ring */
        const uint8_t *const  fl = in.flag + base;
        const uint32_t startK = in.startAt == 0u ? kF : ((in.startAt & 0x7FFFu) < kF ? (in.startAt & 0x7FFFu) : kF) - 1u;
        const bool     off    = (in.startAt & kOff) != 0u;
        Frame         &q      = f[1];
        if (startK < kF && !off && in.timed) {
            calm   = calmBefore(in, in.first);
            markAt = in.first + startK;
            marked = true;
        }
        if (len == 0u) {
            at = bin;
        }
        q = {in.first, 0u, 0u, 0u, in.known ? in.corrNa : kNone, in.capNf, (uint16_t)(off ? startK + 1u : 0u), 0u, in.slope, in.move, false, in.known, true};
        if (in.fixed) {
            okRange = 3u;
        }
        const bool value = in.known && in.corrNa != kNone && !in.fixed;
        if (openV != 0u) {
            addVolt(openV, openBin);
        }
        openV          = 0u;
        uint32_t point = 0u;   /* of the voltage that waits */
        for (uint32_t k = 0u; k < kF;) {
            const uint32_t w4 = ((const uint32_t *)(const void *)fl)[k >> 2];   /* the ring is aligned */
            const uint32_t volt = w4 & (w4 >> 1) & 0x01010101u, own4 = read * 0x01010101u;
            if (k != 0u && (k & 3u) == 0u && k < kF - 4u && w4 == (own4 ^ (volt * (3u ^ read))) && read < 3u && (okRange == read || !value) && startK - k >= 4u) {
                for (uint32_t j = 0u; j < 4u && volt != 0u; j++) {   /* nothing but good samples of the range read */
                    if ((volt >> (8u * j) & 1u) != 0u) {
                        addVolt(((uint32_t)c[k + j] << 4) - (read == 0u && !in.fixed ? leanAt(c, fl, k + j) : 0u), phase + j >= kBinUs ? bin + 1u : bin);
                    }
                }
                step(4u);
                k += 4u;
                continue;
            }
            step(pause(fl, k));
            if (k == 0u) {
                q.bin   = f[0].have ? f[0].last : bin;   /* the point the frame before ended in goes on here: with its bin */
                q.phase = (uint8_t)(phase + (bin - q.bin) * kBinUs);
            }
            if (k == startK) {
                mark(off);
            }
            const uint32_t ch = fl[k] & 7u;
            const bool     good = (fl[k] & 0x30u) == 0u;
            if (ch == 3u && good) {
                const uint32_t x = ((uint32_t)c[k] << 4) - (read == 0u && !in.fixed ? leanAt(c, fl, k) : 0u);
                if (k < kF - 3u) {
                    addVolt(x, bin);
                } else {
                    openV   = x;
                    openBin = bin;
                    point   = phase * 2u / 5u;
                }
            } else if (ch < 3u) {
                q.high = q.high || ch == 2u;
                if (good) {
                    read = (uint8_t)ch;
                    if (value && !atEnd(ch, c[k])) {
                        if (okRange != ch && okRange != 3u) {
                            changed(in, in.first + k, okRange, ch);
                        }
                        okRange = (uint8_t)ch;
                    }
                }
            }
            if (k == kF - 1u) {
                q.last = bin;
                q.shut = phase * 2u / 5u == 0u ? bin - 1u : bin;
                if (openV != 0u && (openBin != bin || point != phase * 2u / 5u)) {
                    addVolt(openV, openBin);
                    openV = 0u;
                }
            }
            step(1u);
            k++;
        }
        q.high = q.high || read == 2u;
        for (uint32_t k = 0u; k < nWall; k++) {
            if (!wall[k].seen) {
                look(in, wall[k]);
            }
        }
    }

    static uint32_t leanAt(const uint16_t *c, const uint8_t *fl, uint32_t k)
    {
        const uint32_t p = k != 0u && (fl[k - 1u] & 0x37u) == 0u ? c[k - 1u] : 0u;
        if (p <= 49000u) {
            return 0u;
        }
        const uint32_t o = k > 1u && (fl[k - 2u] & 0x37u) == 0u ? c[k - 2u] : p;
        return lean((p + o) >> 1, c[k]);
    }

    void mark(bool off)
    {
        const int32_t p = (int32_t)(phase * 2u / 5u) - (off ? 0 : kEarly);   /* points before the bin: whole bins back */
        startBin = bin - (uint32_t)((7 - p) >> 3);
        startPt  = (uint8_t)(p & 7);
        hasStart = true;
        startOff = off;
    }

    /* ---- changes of range. Looked up in the ring, which holds 16 ms */

    struct Back {   /* a walk back over the samples from k on, with their time */
        const In &in;
        uint32_t  k, us;   /* us before the sample it started at */
        void prev()
        {
            const uint8_t *const fl = in.flag + (k & in.mask & ~(kF - 1u));
            us += 1u + pause(fl, k & (kF - 1u));
            k--;
        }
        uint8_t  flag() const { return in.flag[k & in.mask]; }
        uint32_t code() const { return in.code[k & in.mask]; }
    };

    /* the point so many us before the sample now read, from the start of its bin */
    int32_t pointBack(uint32_t us) const { return (int32_t)((phase + 40000u - us) * 2u / 5u) - 16000; }

    void changed(const In &in, uint32_t k, uint32_t was, uint32_t now)
    {
        Back b{in, k, 0u};
        for (uint32_t n = 0u; n < 2u * kF; n++) {
            b.prev();
            if ((b.flag() & 0x37u) == was && !atEnd(was, b.code())) {
                break;
            }
        }
        /* the last point before it. In the same point as the first one after it: one sooner */
        const int32_t pt   = (int32_t)(phase * 2u / 5u);
        int32_t       from = pointBack(b.us);
        from               = from == pt ? pt - 1 : from;
        const uint32_t a = bin + (uint32_t)(from >> 3);
        if (now < was) {
            addCut({a, bin, false});
        } else {
            if (nWall == kWalls) {
                memmove(wall, wall + 1, sizeof(wall) - sizeof(wall[0]));
                nWall--;
            }
            wall[nWall++] = {b.k, k, a, usOf((uint32_t)from & 7u), now == 2u, now == 2u, false, false};
            if (was == 0u && now == 1u && marked) {
                climbs(in, b.k, k);
            }
        }
    }

    void addCut(const Cut &c)
    {
        if (nCut == kCuts) {
            memmove(cut, cut + 1, sizeof(cut) - sizeof(cut[0]));
            nCut--;
        }
        cut[nCut++] = c;
    }

    /* Mean of the good voltages of samples a to b, c16. Fewer than least: kNone */
    static int32_t meanVolt(const In &in, uint32_t a, uint32_t b, uint32_t least)
    {
        uint32_t s = 0u, n = 0u;
        for (; a != b; a++) {
            if ((in.flag[a & in.mask] & 0x37u) == 3u) {
                s += ((uint32_t)in.code[a & in.mask] << 4) - (in.fixed ? 0u : leanAt(in.code + (a & in.mask & ~(kF - 1u)), in.flag + (a & in.mask & ~(kF - 1u)), a & (kF - 1u)));
                n++;
            }
        }
        return n < least ? kNone : (int32_t)(s / n);
    }

    /* A load made this change, not a move of the output ahead: OUT+ is up by 6 mV at the first samples */
    void look(const In &in, Wall &w0)
    {
        const uint32_t end = in.first + kF, to = w0.to + 10u;
        w0.seen            = (int32_t)(end - to) >= 0;
        const int32_t before = meanVolt(in, w0.from - 62u, w0.from, 8u), after = meanVolt(in, w0.to, w0.seen ? to : end, 2u);
        w0.loaded = w0.high || (before != kNone && after != kNone && after - before >= c16(6e-3));
        w0.cut    = w0.loaded && before != kNone;
    }

    /* LOW over the 120 points before sample k, code x 16. kNone: not in LOW all the time, or not calm */
    PA_COLD_INL static int32_t calmBefore(const In &in, uint32_t k)
    {
        uint32_t n = 0u, sum = 0u, lo = 0xFFFFFFFFu, hi = 0u, was = 0u;
        for (uint32_t back = 1u; back < 2u * kF && n < 240u; back++) {
            const uint32_t i = (k - back) & in.mask;
            const uint8_t  fl = in.flag[i];
            if ((fl & 0x30u) != 0u || (fl & 7u) == 3u) {
                continue;
            }
            if ((fl & 7u) != 0u || in.code[i] < 107u) {
                return kNone;
            }
            sum += in.code[i];
            if ((n & 1u) != 0u) {   /* two samples are a point */
                const uint32_t p = was + in.code[i];
                lo = p < lo ? p : lo;
                hi = p > hi ? p : hi;
            }
            was = in.code[i];
            n++;
        }
        return n < 240u || hi - lo >= 2u * 1258u ? kNone : (int32_t)(sum * 16u / 240u);   /* 12 uA */
    }

    /* A rise that the unit times: it starts with the change into MID (lowmid.rs) */
    PA_COLD_INL void climbs(const In &in, uint32_t from, uint32_t to)
    {
        const int32_t gone = (int32_t)(to - markAt);
        if (calm == kNone || gone < -20 || gone >= 2500) {
            return;
        }
        uint32_t s = 0u, n = 0u, held = 0u;
        for (uint32_t k = from; from - k < 130u; k--) {
            const uint8_t fl = in.flag[k & in.mask];
            if ((fl & 0x30u) != 0u || (fl & 7u) == 3u) {
                continue;
            }
            if ((fl & 7u) != 0u) {
                break;
            }
            held++;
            if (from - k < 15u) {
                s += in.code[k & in.mask];
                n++;
            }
        }
        if (n == 0u || held < 80u) {
            return;
        }
        const int32_t low = (int32_t)(s * 16u / n), volt = meanVolt(in, to - 400u, to, 8u), deep = calm - low;
        /* LOW code x 16: 104.86 a uA, 1313 x 16 at 0 */
        const bool once = gone <= 20 && volt >= c16(1.7) && volt < c16(2.9) && low >= 21008 - 524 && low < 21008 + 2621;
        const bool dip  = gone >= 0 && deep >= 15 * 10486 / 100 * 16 && deep < 110 * 10486 / 100 * 16 && low >= 21008 + 524 * 16 && low < 21008 + 2621 * 16 && volt >= c16(2.0);
        if (once || dip) {
            Back    b{in, to, 0u};   /* the first point out of LOW, with a value or not */
            int32_t pt = (int32_t)(phase * 2u / 5u);
            while (b.k != from) {
                const uint8_t fl = b.flag();
                pt = (fl & 7u) != 3u ? pointBack(b.us) : pt;
                b.prev();
            }
            pt      = pt == pointBack(b.us) ? pt + 1 : pt;
            riseBin = bin + (uint32_t)(pt >> 3);
            risePt  = (uint8_t)(pt & 7);
            hasRise = true;
        }
    }

    /* ---- the frame that waits */

    float mean16(uint32_t k)   /* OUT+ of a bin, c16, or of the next one with samples */
    {
        while ((slot(k) & 15u) == 0u && k + 1u < len) {
            k++;
        }
        const uint32_t x = slot(k), n = x & 15u;
        return n == 0u ? 0.0f : (float)(x >> 4) * (n == 4u ? 0.25f : inv((float)n));
    }

    /* Square of the noise of one voltage sample, c16: how far each bin lies off the middle of its neighbours. The median, by the bits of the
     * number, 7 a pass: to 0.2 % */
    float noise()
    {
        uint32_t want = 0u, base = 0u;
        for (uint32_t pass = 0u; pass < 2u; pass++) {
            memset(w.hist, 0, sizeof(w.hist));
            uint32_t        all = 0u, a = 0u, b = 0u;
            const uint32_t *p = v + head, *const end = v + kBins;
            for (uint32_t k = len; k != 0u; k--) {
                const uint32_t c = *p++;
                p                = p == end ? v : p;
                Bits t;
                if (((a ^ 4u) | (b ^ 4u) | (c ^ 4u)) << 28 == 0u) {   /* four samples in each */
                    const float d = (float)((int32_t)((a >> 4) + (c >> 4)) - (int32_t)(b >> 4) * 2);
                    t.f = d * d * (0.6666667f / 16.0f) + 0.0625f;   /* from 2^-4 on */
                } else if ((a & 15u) == 0u || (b & 15u) == 0u || (c & 15u) == 0u) {
                    a = b;
                    b = c;
                    continue;
                } else {
                    const float wa = inv((float)(a & 15u)), wb = inv((float)(b & 15u)), wc = inv((float)(c & 15u));
                    const float d = (float)(a >> 4) * wa - 2.0f * (float)(b >> 4) * wb + (float)(c >> 4) * wc;
                    t.f = d * d * inv(wa + 4.0f * wb + wc) + 0.0625f;
                }
                a = b;
                b = c;
                all++;
                const uint32_t key = (t.u - 0x3D800000u) >> 14;   /* 14 bits: 32 octaves of 512 */
                if (pass == 0u) {
                    w.hist[key >> 7]++;
                } else if (key >> 7 == base) {
                    w.hist[key & 127u]++;
                }
            }
            if (all == 0u) {
                return (float)(1e-3 / kC16V * (1e-3 / kC16V));
            }
            want       = pass == 0u ? all / 2u : want;
            uint32_t i = 0u;
            while (want >= w.hist[i]) {
                want -= w.hist[i++];
            }
            base = (base << 7) | i;
        }
        Bits t;
        t.u = (base << 14) + 0x3D802000u;   /* the middle of the step */
        t.f = (t.f - 0.0625f) * (float)(1.0 / (0.6745 * 0.6745));
        constexpr float kLeast = (float)(1e-4 / kC16V * (1e-4 / kC16V));
        return t.f < kLeast ? kLeast : t.f;
    }

    /* Least squares over a value, a line and one or two powers of the time from the start on. */
    struct Fit {
        float   c[4];
        int32_t zero;   /* half points from bin 0 to the start */
        uint8_t n, sh[2], pow[2];
        int32_t from, to;   /* bins */
        int32_t row(uint32_t i, int32_t z) const   /* i from 2 on */
        {
            return (int32_t)(((int64_t)(z * z) * (pow[i - 2u] == 3u ? z : 1)) >> sh[i - 2u]);
        }
        /* c16 a bin */
        PA_COLD_INL float at(int32_t k, int32_t half = 7) const   /* half points into the bin */
        {
            const int32_t x = 16 * k + half - zero;
            const float   z = (float)(x > 0 ? x : 0);
            float         s = c[1];
            for (uint32_t i = 2u; i < n; i++) {
                Bits t;
                t.u = (127u - sh[i - 2u]) << 23;   /* 2^-sh */
                s += c[i] * z * t.f * (pow[i - 2u] == 2u ? 2.0f : 3.0f * z);
            }
            return s * 16.0f;
        }
    };

    PA_COLD_INL bool fit(Fit &q, int32_t from, int32_t to, int32_t zero)
    {
        int64_t        m[4][4] = {};
        const uint32_t n = q.n;
        const float    v0 = mean16((uint32_t)from);
        q.zero = zero;
        q.c[0] = q.c[1] = q.c[2] = q.c[3] = 0.0f;
        for (uint32_t pass = 0u;; pass++) {   /* solved, then what it leaves is solved again: one pass is off by the rounding of the sums */
            float g[4][5] = {}, left[2] = {}, rows[2] = {};
            for (int32_t k = from; k < to; k++) {
                const float cnt = (float)(slot((uint32_t)k) & 15u);
                if (cnt == 0.0f) {
                    continue;
                }
                const int32_t x = 16 * k + 7 - zero, h = x > 0;
                const int32_t a[4] = {1, x, q.row(2u, h ? x : 0), n > 3u ? q.row(3u, h ? x : 0) : 0};
                float         e = mean16((uint32_t)k) - v0;
                for (uint32_t i = 0u; i < n; i++) {
                    e -= q.c[i] * (float)a[i];
                }
                for (uint32_t i = 0u; i < n; i++) {
                    g[i][n] += cnt * e * (float)a[i];
                    for (uint32_t j = 0u; pass == 0u && j < n; j++) {
                        m[i][j] += (int64_t)a[i] * (a[j] * (int32_t)cnt);
                    }
                }
                left[h] += cnt * e * e;
                rows[h] += 1.0f;
            }
            if (pass == 2u) {   /* what it leaves before and after the start */
                return rows[0] != 0.0f && rows[1] != 0.0f && root(left[1] * inv(rows[1])) < root(left[0] * inv(rows[0]) + 1e-6f) * 1.5f + (float)(0.2e-3 / kC16V);
            }
            for (uint32_t i = 0u; i < n; i++) {
                for (uint32_t j = 0u; j < n; j++) {
                    g[i][j] = real(m[i][j]);
                }
            }
            for (uint32_t i = 0u; i < n; i++) {   /* the matrix is positive: its diagonal is the pivot */
                if (g[i][i] <= 0.0f) {
                    return false;
                }
                const float p = inv(g[i][i]);
                for (uint32_t j = i; j <= n; j++) {
                    g[i][j] *= p;
                }
                for (uint32_t k = 0u; k < n; k++) {
                    const float u = g[k][i];
                    for (uint32_t j = i; k != i && j <= n; j++) {
                        g[k][j] -= u * g[i][j];
                    }
                }
            }
            for (uint32_t i = 0u; i < n; i++) {
                q.c[i] += g[i][n];
            }
        }
    }

    PA_COLD_INL bool fall(Fit &q)
    {
        const int32_t n = rel(startBin), span = startOff ? kSquare : kCube;
        if (!hasStart || n < kRestMin || (int32_t)len < n + span) {
            return false;
        }
        q.n      = 3u;
        q.pow[0] = startOff ? 2u : 3u;
        q.sh[0]  = startOff ? 4u : 16u;
        if (!fit(q, n > kRest ? n - kRest : 0, n + span, 16 * n + 2 * startPt) || q.c[2] >= 0.0f) {
            return false;
        }
        q.from = n;
        q.to   = n + span;   /* and the first points of the next bin */
        return true;
    }

    PA_COLD_INL bool climb(Fit &q)
    {
        const int32_t n = rel(riseBin), zero = 8 * n + risePt + kUpFrom, z = zero >> 3;
        const int32_t to = z + kUpBins < (int32_t)len ? z + kUpBins : (int32_t)len;
        if (!hasRise || n < kRestMin || to < z + kUpLeast) {
            return false;
        }
        q.n = 4u;
        q.pow[0] = 2u;
        q.pow[1] = 3u;
        q.sh[0]  = 10u;
        q.sh[1]  = 20u;
        if (!fit(q, n > kRest ? n - kRest : 0, to, 2 * zero)) {
            return false;
        }
        q.from = n;
        q.to   = to - kUpEnd;
        return true;
    }

    /* The lines of one frame. */
    struct Lines {
        Win      win[8];
        int32_t  v0, x0, n;
        int32_t  start, kink;   /* bins, or -1 */
        bool     moving;
    };

    /* One bin in (sign 1) or out of a window */
    inline __attribute__((always_inline)) void bring(const Lines &a, Win &q, int32_t k, int32_t sign)
    {
        const uint32_t i = head + (uint32_t)k, b = v[i >= kBins ? i - kBins : i];
        const int32_t  n = (int32_t)(b & 15u), x = k - a.x0, c = n * sign, y = ((int32_t)(b >> 4) - a.v0 * n) * sign, cx = c * x;
        q.s0 += c;
        q.s1 += cx;
        q.s2 += y;
        q.s3 += cx * x;
        q.s4 += (int64_t)y * x;
    }
    void slide(const Lines &a, Win &q, int32_t l, int32_t r)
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

    /* The stretch around bin i without a change of range. The bin of a change holds both sides: left out. */
    struct Span { int32_t lo, hi; };
    Span whole(const Lines &a, int32_t i) const
    {
        Span s = {0, a.n};
        for (uint32_t k = 0u; k < nCut; k++) {
            const Cut &c = cut[k];
            if (rel(c.b) < 0 || (a.moving && c.coarser)) {
                continue;
            }
            const int32_t from = rel(c.a) < 0 ? 0 : rel(c.a), to = rel(c.b);
            if (i <= from) {
                s.hi = from < s.hi ? from : s.hi;
            } else {
                const int32_t q = to + 1 < a.n ? to + 1 : a.n;
                s.lo = q > s.lo ? q : s.lo;
            }
        }
        return s;
    }
    /* Too short for a line between two changes: the slope after them, or before them when the last one is to a coarser range */
    Span part(const Lines &a, int32_t i) const
    {
        const Span me = whole(a, i);
        if (nCut == 0u || me.hi >= me.lo + kMin) {
            return me;
        }
        bool    coarse = false;
        int32_t before = 0;
        for (uint32_t k = 0u; k < nCut; k++) {
            const Cut &c = cut[k];
            if (rel(c.b) < 0 || (a.moving && c.coarser)) {
                continue;
            }
            const int32_t from = rel(c.a) < 0 ? 0 : rel(c.a);
            coarse = coarse || (c.coarser && from == me.hi);
            before = rel(c.b) < me.lo && from > before ? from : before;
        }
        if (me.lo > 0 && coarse) {
            const Span p = whole(a, before);
            return p.hi >= p.lo + kMin ? p : Span{0, 0};
        }
        for (Span p = me; p.hi < a.n;) {
            const Span q = whole(a, p.hi + 1);
            if (q.hi <= p.hi) {
                break;
            }
            if (q.hi >= q.lo + kMin) {
                return q;
            }
            p = q;
        }
        return me;
    }

    /* c16 a bin. early: a wider window did not agree. noise2: c16. before: of the part of the bin up to a wall */
    float line(Lines &a, int32_t i, bool before, float noise2, bool &early)
    {
        early = false;
        if (i < 0 || i >= a.n) {
            return 0.0f;
        }
        const auto mn = [](int32_t x, int32_t y) { return x < y ? x : y; };
        const auto mx = [](int32_t x, int32_t y) { return x > y ? x : y; };
        const bool free = nCut == 0u && nWall == 0u && a.kink < 0 && (a.start < 0 || i >= a.start);   /* no limit but the ends */
        Span       p    = free ? Span{0, a.n} : part(a, i);
        for (uint32_t k = 0u; k < nWall && !a.moving; k++) {
            const int32_t q = rel(wall[k].bin);
            if (wall[k].loaded && q >= 0 && (i < q || (before && i == q)) && q >= p.lo + kMin) {
                p.hi = mn(p.hi, q);
            }
        }
        float    seen[8], far[8], s = 0.0f;
        uint32_t n = 0u;
        for (uint32_t h = 0u; h < 8u; h++) {
            int32_t l = mx(i - kHalf[h], 0), r = mn(i + mn(kHalf[h], kAhead) + 1, a.n);
            if (free) {
            } else if (a.start >= 0 && i < a.start) {
                r = mn(r, a.start);
                l = mn(l, mx(r - kMin, 0));
            } else if (a.kink >= 0 && i < a.kink) {
                r = mn(r, a.kink);
                l = mn(l, mx(r - kMin, 0));
            } else if (a.kink >= 0) {
                const int32_t q = mx(l, a.kink + 1);
                l = mn(q, a.n);
                r = mn(mx(r, q + kMin), a.n);
            }
            if (!free && (l < p.lo || r > p.hi)) {
                const int32_t top = mx(p.hi, p.lo), l1 = mn(mx(l, p.lo), top), r1 = mn(mx(r, p.lo), top);
                l = mx(mn(l1, mx(r1 - kMin, 0)), p.lo);
                r = mx(mn(mx(r1, l1 + kMin), p.hi), p.lo);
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
                    early = true;
                    return s;
                }
            }
            seen[n]  = y;
            far[n++] = e;
            s        = y;
        }
        return s;
    }

    /* 8 nA: slope g, OUT+ in c16, and in a move what its later parts see */
    float amps(float g, float volt, float cap)
    {
        constexpr float kClear = slopeOf(20.0), kPerFull = 1.0f / slopeOf(1.0);
        float           t;
        volt = volt < 0.0f ? 0.0f : volt;
        if (!own) {
            const float x = -g * kPerFull, part1 = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
            t = 1.056f * (1.0f - perV(0.011) * volt * part1) * g;
        } else if (g > kClear || (g >= -kClear && lateIs[1] > 0.0f)) {
            t = (1.00663f + perV(0.00207) * volt - perV(0.00092) * (ownFrom < 0.0f ? 0.0f : ownFrom)) * g + 0.0939f * lateIs[0] +
                (0.0028f - perV(0.00045) * volt) * lateIs[1];
        } else {
            t = (1.0092f + perV(0.00119) * volt) * g + 0.0964f * lateIs[0] +
                (lateIs[1] < 0.0f ? -0.0064f + perV(0.00043) * volt : 0.0106f - perV(0.00157) * volt) * lateIs[1];
        }
        return t * cap;
    }

    void later(float g)   /* one bin of the later parts */
    {
        constexpr float kStep[2] = {0.0644930f, 0.00199800f};   /* 1 - exp(-20 us / 0.3 ms), ... 10 ms */
        for (uint32_t k = 0u; k < 2u; k++) {
            const float was = late[k];
            late[k]   = was + (g - was) * kStep[k];
            lateIs[k] = (was + late[k]) * 0.5f;
        }
    }

    static void put24(uint8_t *p, float v24)
    {
        const int32_t x = (int32_t)(v24 + (v24 < 0.0f ? -0.5f : 0.5f));
        p[0] = (uint8_t)x;
        p[1] = (uint8_t)(x >> 8);
        p[2] = (uint8_t)(x >> 16);
    }

    void work();
    void forget(uint32_t last);
};

inline void Engine::forget(uint32_t last)
{
    while (len != 0u && (int32_t)(last + 1u - at) > (int32_t)kBack) {
        at++;
        len--;
        head = head + 1u == kBins ? 0u : head + 1u;
    }
    uint32_t n = 0u;
    for (uint32_t k = 0u; k < nCut; k++) {
        if (rel(cut[k].b) >= 0) {
            cut[n++] = cut[k];
        }
    }
    nCut = (uint8_t)n;
    n    = 0u;
    for (uint32_t k = 0u; k < nWall; k++) {   /* edge.rs keeps them for 160 points behind the change */
        if ((int32_t)(wall[k].to + 400u - f[1].first) >= 0) {
            wall[n++] = wall[k];
        }
    }
    nWall    = (uint8_t)n;
    hasStart = hasStart && rel(startBin) + kCube >= 0;
    hasRise  = hasRise && rel(riseBin) >= 0;
    hasKink  = hasKink && rel(kinkBin) >= 0;
}

inline void Engine::work()
{
    const Frame &q = f[0];
    Out         &o = out[(q.first / kF) % kOuts];
    memset(&o, 0, sizeof(o));
    o.first    = q.first;
    o.phase    = q.phase;
    o.curve[0] = 255u;
    if (q.known) {
        o.did = kDidBend | kDidCap;
        if ((q.slope || q.off != 0u) && q.corr != kNone && corrWas != kNone && f[1].corr != kNone) {
            o.bend[0] = (corrWas - q.corr) / 2;
            o.bend[1] = (f[1].corr - q.corr) / 2;
        }
    }
    corrWas = q.corr;
    for (uint32_t k = 0u; k < nWall; k++) {   /* the lines end at a change that a load made */
        if (wall[k].cut && (int32_t)(wall[k].to - f[1].first) < 0) {
            wall[k].cut = false;
            addCut({wall[k].bin, wall[k].bin, true});
        }
    }
    const bool closing = !q.slope && q.off != 0u;   /* a switch-off: its first 0.3 ms only */
    if (!q.known || (!q.slope && !closing) || q.capNf <= 0) {
        forget(q.shut);
        return;
    }
    const bool     moving = q.move || f[1].move;
    const float    now    = noise();
    if (moving) {
        level  = 0.0f;
        levelN = 0u;
    } else {
        levelN            = levelN < 128u ? (uint8_t)(levelN + 1u) : levelN;
        level += (root(now) - level) * inv((float)levelN);
    }
    Fit        down, up;
    const bool falls = fall(down), climbsNow = climb(up);
    if (!moving && !own && !falls && !climbsNow && !q.high) {   /* LOW and MID at a steady voltage: as measured */
        forget(q.shut);
        return;
    }
    if (falls) {
        kinkBin = startBin;
        hasKink = true;
    }
    Lines a;
    a.n      = (int32_t)len;
    a.x0     = a.n / 2;
    a.start  = hasStart && rel(startBin) >= 0 ? rel(startBin) : -1;
    a.kink   = hasKink ? rel(kinkBin) : -1;
    a.moving = moving;
    a.v0 = (int32_t)mean16(0u);
    for (Win &x : a.win) {
        x = {0, 0, 0, 0, 0, 0, 0};
    }
    const int32_t first = rel(q.bin), last = rel(q.last), n = last - first + 1 < (int32_t)kFrameBins ? last - first + 1 : (int32_t)kFrameBins;
    uint32_t      earlyN = 0u;
    int32_t       earlyAt = 0;
    for (int32_t k = 0; k < n; k++) {
        bool early;
        w.s[k] = line(a, first + k, false, now, early);
        earlyN += early ? 1u : 0u;
        earlyAt = early ? k : earlyAt;
    }
    if (!moving && earlyN == 1u && nCut == 0u && nWall == 0u) {
        if (level * level > now) {
            bool early;
            w.s[earlyAt] = line(a, first + earlyAt, false, level * level, early);
        }
    }
    /* a bin that is one thing up to a point and another behind it */
    struct Part { int32_t k; float g; int32_t pts; } part[kEnds];
    uint32_t parts = 0u;
    int32_t  square = -1, climbAt = climbsNow && risePt > 4u ? up.from - 1 - first : -1;   /* the bin a switch-off starts in: the line behind the start goes on to its middle */
    /* The page takes the whole bin for what its middle is, and the points of a curve for the curve besides */
    down.to += falls && startPt > 4u ? 1 : 0;
    up.from += climbsNow && risePt > 4u ? 1 : 0;
    if (falls && startPt != 0u && startPt <= 4u && down.to - first >= 0 && down.to - first < n) {   /* the curve ends in it */
        part[parts++] = {down.to - first, down.at(down.to, startPt - 1), startPt};
    }
    if (falls && startPt != 0u && down.from >= first && down.from - first < n) {   /* and starts in it */
        part[parts++] = {down.from - first, down.at(down.from, -16), startPt};
    }
    for (int32_t k = 0; k < n; k++) {   /* the curve of a start in place of the lines */
        const int32_t b = first + k;
        if (k == climbAt) {   /* a rise starts late in it */
            part[parts++] = {k, w.s[k], risePt};
            w.s[k]        = up.at(b);
        }
        const Fit    *c = falls && b >= down.from && b < down.to ? &down : climbsNow && b >= up.from && b < up.to ? &up : nullptr;
        if (c != nullptr) {
            w.s[k]     = c->at(b);
            o.curve[0] = o.curve[0] == 255u ? (uint8_t)k : o.curve[0];
            o.curve[1] = (uint8_t)k;
            square     = c == &down && startOff && b == down.from ? k : square;
        }
    }
    /* the later parts of a move */
    if (moving) {
        if (!own) {
            own       = true;
            ownNext   = q.bin;
            ownFrom   = 0.0f;
            late[0] = late[1] = 0.0f;
            lateIs[0] = lateIs[1] = 0.0f;
            on        = false;
        }
        ownEnd  = q.last;
        ownFrom = !on && (slot((uint32_t)first) & 15u) != 0u ? mean16((uint32_t)first) : ownFrom;
    }
    on  = moving;
    own = own && (int32_t)(q.bin - ownEnd) <= kAfter;
    for (; own && (int32_t)(q.bin - ownNext) > 0; ownNext++) {
        later(0.0f);
    }
    const float      cap  = (float)(kC16V / (kBinUs * 1e-6) / 8.0) * (float)q.capNf;   /* c16 a bin to 8 nA: nF x V/s is nA */
    const int32_t    stop = closing && hasStart ? rel(startBin) * 8 + startPt + 8 * kSquare : 0x7FFFFFFF;   /* point */
    float            volt = (float)a.v0;
    float            top = 0.0f, endV[kEnds];
    for (int32_t k = 0; k < n; k++) {
        const uint32_t b = q.bin + (uint32_t)k;
        volt             = (slot((uint32_t)(first + k)) & 15u) != 0u ? mean16((uint32_t)(first + k)) : volt;
        const float   keep[2] = {late[0], late[1]};
        const float   keepIs[2] = {lateIs[0], lateIs[1]};
        const bool    whole1 = (int32_t)(q.shut - b) >= 0;   /* the last bin may go on in the next frame: counted there */
        if (own && (int32_t)(b - ownNext) >= 0) {
            later(w.s[k]);
            ownNext = whole1 ? b + 1u : ownNext;
        }
        const auto end = [&](float g, uint32_t us) {
            if (o.ends < kEnds) {
                endV[o.ends]    = amps(g, volt, cap);
                o.end[o.ends++] = {(uint8_t)k, (uint8_t)us, {0u, 0u, 0u}};
            }
        };
        for (uint32_t j = 0u; j < nWall && !moving; j++) {   /* the samples before a change in this bin have a line of their own */
            if (wall[j].loaded && wall[j].bin == b) {
                bool          early;
                const float   g = line(a, first + k, true, now, early);
                end(g, wall[j].us);
            }
        }
        for (uint32_t j = 0u; j < parts; j++) {
            if (part[j].k == k) {
                end(part[j].g, usOf((uint32_t)part[j].pts - 1u));
            }
        }
        float i = amps(k != square ? w.s[k] : 2.0f * down.at(first + k + 1) - down.at(first + k + 2), volt, cap);
        const int32_t pts = stop - 8 * (first + k);
        if (pts < 8) {
            if (pts > 0 && !falls) {   /* the switch-off's 0.3 ms end inside this bin; with a curve it is there already */
                end(w.s[k], usOf((uint32_t)pts - 1u));
            }
            i = 0.0f;
        }
        if (!whole1) {
            late[0]   = keep[0];
            late[1]   = keep[1];
            lateIs[0] = keepIs[0];
            lateIs[1] = keepIs[1];
        }
        w.s[k] = i;
        i      = i < 0.0f ? -i : i;
        top    = i > top ? i : top;
    }
    for (uint32_t k = 0u; k < o.ends; k++) {
        const float i = endV[k] < 0.0f ? -endV[k] : endV[k];
        top           = i > top ? i : top;
    }
    float unit = 1.0f;
    for (; top * unit > 8388606.0f && o.shift < 24u; o.shift++) {
        unit *= 0.5f;
    }
    for (int32_t k = 0; k < n; k++) {
        put24(o.v + 3 * k, w.s[k] * unit);
    }
    for (uint32_t k = 0u; k < o.ends; k++) {
        put24(o.end[k].v, endV[k] * unit);
    }
    o.n = (uint8_t)n;
    forget(q.shut);
}

}  // namespace CapCurrent
