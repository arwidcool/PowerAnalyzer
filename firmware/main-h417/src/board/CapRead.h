/*
 * board/CapRead.h - one reading = the mean of its own raw samples, less the zero and the capacitor's current over the same time.
 * HARD RULE (owner 12-22): the measured current is never filtered, held or delayed. Portable, tested by test/capread_test.cpp.
 *
 * OUT+ at the two ends of a reading decides the capacitor's charge: 45 uV of noise on 44 uF is 20 nA in 0.1 s. So OUT+ at an
 * end is taken from 4 ms on both sides of it, and the result is there 4 ms after its last sample.
 * While the setpoint moves, the capacitor takes mA (known to 1 %) or holds the sensor at its floor: those steps give no DUT
 * current. A reading takes its other steps; with too few of them there is no reading (kNone), never an old value.
 */
#pragma once

#include <stdint.h>

namespace CapRead {

constexpr int32_t  kNone    = INT32_MIN;
constexpr uint32_t kHalf    = 4u;       /* steps on each side of an edge */
constexpr uint32_t kBack    = 6u;       /* a move is OUT+ over this many steps ... */
constexpr int32_t  kMoveUv  = 1200;     /* ... by more than this */
constexpr uint32_t kMinUs   = 20000u;   /* fewer good samples than this beside a move: no reading */
constexpr uint32_t kRing    = 32u;      /* steps the sums are kept for: 32 ms */
constexpr uint32_t kDelay   = kHalf;

struct Mark {
    uint32_t n;      /* steps before it */
    bool     have;
    int64_t  x, f;   /* fC: current less capacitor over the good steps, capacitor over all */
    int32_t  e;      /* fC / 1024: what OUT+'s noise put in at this edge */
    uint32_t tGood, tAll;
};

struct Reader {
    struct Step {
        int32_t  uv, na, full;
        uint32_t dt;
        bool     cmd, floor;
    };
    struct Sum {
        int64_t  x, f;
        int32_t  e;
        uint32_t tGood, tAll;
    };
    Step     s[kRing];
    Sum      c[kRing];
    int32_t  sm[8];   /* OUT+ over 9 steps, the last ones */
    uint32_t n;       /* steps taken */
    Sum      now;

    void reset() { n = 0u; now = {}; }

    /* na: the step's mean of all samples, zero off. full: the capacitor's current with OUT+'s own move in it.
     * cmd: a setpoint move is on or has just ended. floor: the sensor stood at its floor. */
    void step(int32_t uv, int32_t na, int32_t full, uint32_t dt, bool cmd, bool floor, int32_t nf)
    {
        s[n % kRing] = {uv, na, full, dt, cmd, floor};
        n++;
        if (n < 2u * kHalf + 1u) {
            if (n > kHalf) {
                c[(n - 1u - kHalf) % kRing] = now;
            }
            return;
        }
        const uint32_t p = n - 1u - kHalf;
        const Step    &q = s[p % kRing];
        int32_t        a = 0, b = 0;   /* offsets from the middle one: 8 x 15 V would not fit */
        for (uint32_t k = 0u; k < kHalf; k++) {
            a += s[(p - k) % kRing].uv - q.uv;
            b += s[(p + 1u + k) % kRing].uv - q.uv;
        }
        const int32_t m = q.uv + (a + b + s[(p - kHalf) % kRing].uv - q.uv) / 9;
        const int32_t old = p >= kBack + kHalf ? sm[(p - kBack) & 7u] : m;
        sm[p & 7u]        = m;
        const int32_t d   = m - old;
        const bool bad    = q.cmd && (q.floor || d > kMoveUv || d < -kMoveUv);
        now.f += (int64_t)q.full * q.dt;
        now.tAll += q.dt;
        if (!bad) {
            now.x += (int64_t)(q.na - q.full) * q.dt;
            now.tGood += q.dt;
        }
        const int32_t r = b - a;   /* 4 x the move from one side to the other */
        now.e = bad || r > (int32_t)kHalf * kMoveUv || r < -(int32_t)kHalf * kMoveUv
                    ? 0 : -(int32_t)(((int64_t)(a + b) * nf / (int32_t)(2u * kHalf)) / 1024);
        c[p % kRing] = now;
    }

    void mark(Mark &m) const { m = {n, false, 0, 0, 0, 0u, 0u}; }

    /* true once the sums at the mark are known. Call it at least every 20 ms. */
    bool ready(Mark &m) const
    {
        if (!m.have && n >= m.n + kHalf && m.n != 0u) {
            const Sum &q = c[(m.n - 1u) % kRing];
            m.x = q.x;  m.f = q.f;  m.e = q.e;  m.tGood = q.tGood;  m.tAll = q.tAll;
            m.have = n < m.n + kRing - 1u;
        }
        return m.have;
    }
};

/* fC over us is nA. The charge is taken down to 32 bits by as much as it needs: with a fixed 1/1024 a reading of 0.1 s over
 * 44 mA overflowed, 2 A beside a setpoint move came out as 9 mA [host test] 26.729 */
inline int32_t over(int64_t fc, uint32_t us)
{
    const bool     neg = fc < 0;
    const uint64_t m   = (uint64_t)(neg ? -fc : fc);
    uint32_t       s   = 10u;
    while (m >> s > 0xFFFFFFFFu) {
        s++;
    }
    const uint32_t u = (uint32_t)(m >> s);
    uint32_t       r = u / us, rest = u % us;
    for (uint32_t k = 0u; s != 0u && us <= 0x7FFFFFFFu; s -= k) {   /* the rest, as many bits a step as fit */
        for (k = 1u; k < s && us <= 0xFFFFFFFFu >> (k + 1u); k++) {
        }
        r    = (r << k) + (rest << k) / us;
        rest = (rest << k) % us;
    }
    return neg ? -(int32_t)r : (int32_t)r;
}

/* Between two marks that are ready. na: the mean of exactly the reading's samples. */
inline int32_t reading(const Mark &a, const Mark &b, int32_t na)
{
    const uint32_t all = b.tAll - a.tAll, good = b.tGood - a.tGood;
    if (all == 0u) {
        return kNone;
    }
    const int64_t e = ((int64_t)b.e - a.e) * 1024;
    if (good == all) {
        return na - over(b.f - a.f - e, all);
    }
    return good < kMinUs ? kNone : over(b.x - a.x + e, good);
}

}  // namespace CapRead
