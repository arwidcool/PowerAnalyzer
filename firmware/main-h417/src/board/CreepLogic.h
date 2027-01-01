/*
 * board/CreepLogic.h - what the 47 uF soaks up after a voltage step: the fitted units (run log 26.329 to 26.341).
 *
 * Every unit holds a charge that follows OUT+ (u) through a curve g; its current is its weight in nF times the change.
 *   Lag    x += (g - x)(1 - e^(-dt/t))
 *   Creep  dx/dt = s / t x sinh((g - x) / s): fast while far off, nearly frozen when near
 *   Worn   a lag whose share depends on how much OUT+ moved lately: times m / (m + aa) - 0.5, m the volts moved, fading
 *   Play   follows only the part of a move past r, and that fades to u; then a lag
 *   Trap   fills with tc above vj, empties with te below
 *   Bent   a lag whose speed is e^E: E straight in u, |d|, the sign of d and in how far OUT+ lay from here lately;
 *          its charge is its state, or the square of it (sq)
 * It only gives the capacitor's current; the measured current is never touched (HARD RULE, owner 12-22).
 * Weights and times: board/CreepFit.h, generated. The charging current of the 47 uF itself is CapLogic's.
 *
 * Every step is exact for any dt. Integers, multiplies only: the V5F image has no FPU code and no divide (SoftDiv.h).
 * Test: test/creep_test.cpp, against the same units in double. Pure, also built by the host tests.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board/CreepFit.h"
#include "pa_cold.h"

namespace CreepLogic {

template <typename T, uint32_t N> constexpr uint8_t count(const T (&)[N]) { return (uint8_t)N; }
constexpr uint8_t  kNL = count(kLag), kNC = count(kCreep), kNA = count(kWorn), kNM = count(kMemPer), kNR = count(kPair), kNP = count(kPlay), kNT = count(kTrap), kNB = count(kBent);
constexpr uint32_t kTickUs = 10000u;   /* the moves of OUT+ are summed over 10 ms, those over 3 mV count */
constexpr int32_t  kMovedUv = 3000;

inline constexpr uint32_t kExp[8] = {2147483648u, 1969251188u, 1805811301u, 1655936265u, 1518500250u, 1392470869u, 1276901417u, 1170923762u};   /* 2^31 x 2^(-i/8) */
inline constexpr uint32_t kRec[32] = {   /* 2^32 / (1 + (i + 0.5) / 32) */
    4228890876u, 4102655328u, 3983737782u, 3871519816u, 3765450780u, 3665038759u, 3569842947u, 3479467177u, 3393554407u, 3311782011u, 3233857729u,
    3159516172u, 3088515808u, 3020636340u, 2955676419u, 2893451652u, 2833792855u, 2776544515u, 2721563435u, 2668717543u, 2617884828u, 2568952401u,
    2521815660u, 2476377540u, 2432547849u, 2390242669u, 2349383820u, 2309898378u, 2271718239u, 2234779731u, 2199023256u, 2164392968u};
inline constexpr uint32_t kLn[32] = {    /* 2^32 x ln(1 + (i + 0.5) / 32) */
    66589974u, 196750459u, 323082134u, 445803834u, 565116154u, 681203418u, 794235396u, 904368797u, 1011748572u, 1116509066u, 1218775023u,
    1318662486u, 1416279581u, 1511727226u, 1605099758u, 1696485489u, 1785967210u, 1873622647u, 1959524856u, 2043742599u, 2126340670u, 2207380193u,
    2286918897u, 2365011363u, 2441709246u, 2517061482u, 2591114477u, 2663912276u, 2735496721u, 2805907598u, 2875182766u, 2943358281u};
constexpr uint32_t kLn2   = 2977044472u;   /* ln 2 x 2^32 */
constexpr uint32_t kLog2e = 3098164009u;   /* log2 e x 2^31 */
constexpr uint32_t kThird = 1431655765u, kFifth = 858993459u;   /* 2^32 / 3, / 5: the core has no divide */
constexpr uint64_t kOne   = 1ull << 32;

inline uint32_t mulh(uint32_t a, uint32_t b) { return (uint32_t)(((uint64_t)a * b) >> 32); }

/* (1 - e^-x) / x, x under 0.09, both x 2^32 */
inline uint32_t fallShare(uint32_t x)
{
    uint32_t h = (uint32_t)(kOne - 1u) - mulh(x, kFifth);
    h = (uint32_t)(kOne - 1u) - (mulh(x, h) >> 2);
    h = (uint32_t)(kOne - 1u) - mulh(mulh(x, h), kThird);
    return (uint32_t)(kOne - 1u) - (mulh(x, h) >> 1);
}

/* 2^-t, t x 2^27: the mantissa x 2^31 (0.5 to 1], shifted right by n. Back: 1 - 2^-t, x 2^32 */
inline uint64_t fall(uint32_t t, uint32_t &m, uint32_t &n)
{
    n = t >> 27;
    const uint32_t f = t << 5, x = mulh(f & 0x1FFFFFFFu, kLn2);
    const uint32_t p = mulh(x, fallShare(x));
    const uint32_t k = kExp[f >> 29];
    m = k - mulh(k, p);
    return t < (1u << 24) ? p : kOne - (((uint64_t)m << 1) >> n);
}

/* 1 - e^-(dt / tau), x 2^36 */
inline uint64_t shareOf(uint64_t a)
{
    if (a < (1ull << 36)) {
        return ((a >> 4) * fallShare((uint32_t)(a >> 8))) >> 32;
    }
    if (a >= (16ull << 40)) {
        return (1ull << 36) - 1u;
    }
    uint32_t       m, n;
    const uint64_t o = fall((uint32_t)(((a >> 13) * kLog2e) >> 31), m, n);
    return (o << 4) - (o == kOne ? 1u : 0u);
}

inline uint64_t share(uint32_t perQ40, uint32_t dtUs) { return shareOf((uint64_t)perQ40 * dtUs); }

/* s x ln(1 + X), X x 2^36, result in the unit of s */
inline uint32_t logMove(uint64_t X, uint32_t s)
{
    if (X < (1ull << 31)) {   /* under 1/32: the series, a small move keeps its digits */
        const uint32_t x = (uint32_t)(X >> 4);
        uint32_t h = (uint32_t)(kOne - 1u) - mulh(x, 3435973837u);          /* 4/5 */
        h = (uint32_t)(kOne - 1u) - mulh(mulh(x, h), 3221225472u);          /* 3/4 */
        h = (uint32_t)(kOne - 1u) - mulh(mulh(x, h), 2863311531u);          /* 2/3 */
        h = (uint32_t)(kOne - 1u) - (mulh(x, h) >> 1);
        return (uint32_t)(((uint64_t)mulh((uint32_t)X, h) * s + (1ull << 35)) >> 36);
    }
    const uint64_t y = X + (1ull << 36);
    uint32_t       k = 32u, hi = (uint32_t)(y >> 32);
    for (uint32_t b = 16u; b != 0u; b >>= 1) {
        if ((hi >> b) != 0u) {
            hi >>= b;
            k += b;
        }
    }
    const uint32_t q = (uint32_t)(y >> (k - 31u)), i = (q >> 26) & 31u;
    const int32_t  u = (int32_t)(uint32_t)(((uint64_t)q * kRec[i]) >> 31);   /* less 1, x 2^32, within 1/64 */
    const int32_t  u2 = (int32_t)(((int64_t)u * u) >> 32), u3 = (int32_t)(((int64_t)u2 * u) >> 32), u4 = (int32_t)(((int64_t)u2 * u2) >> 32);
    const uint64_t l = (uint64_t)(k - 36u) * kLn2 + kLn[i] + (uint64_t)(int64_t)(u - (u2 >> 1) + (int32_t)(((int64_t)u3 * (int32_t)kThird) >> 32) - (u4 >> 2));
    return (uint32_t)((l * s + (1ull << 31)) >> 32);
}

/* 1 / x, x and the result x 2^30, x 1 to 2 */
inline uint32_t recip(uint32_t x)
{
    uint32_t r = 1564506521u - (x >> 1);   /* 1.457 - x / 2, then Newton */
    for (uint8_t i = 0u; i < 4u; i++) {
        const uint32_t xr = (uint32_t)(((uint64_t)x * r) >> 30);
        r = (uint32_t)(((uint64_t)r * (0x80000000u - xr)) >> 30);
    }
    return r;
}

/* The move of a creep unit that is d behind, uV x 64. b: share() of its time. With e = exp(-|d| / s)
 *     move = s x ln(1 + b (1 - e^2) / (e (2 - b (1 - e))))
 * Past 18.6 s what is left no longer depends on d: the rest of the way is passed at once. */
inline int32_t move(int32_t d, uint64_t b, const Creep &s)
{
    const uint32_t all = d < 0 ? 0u - (uint32_t)d : (uint32_t)d, ad = all < s.max ? all : s.max;
    if (ad == 0u) {
        return 0;
    }
    uint32_t       m, n;
    const uint64_t o  = fall((uint32_t)(((uint64_t)ad * s.perUv) >> 27), m, n);   /* 1 - e */
    const uint64_t a2 = (o * (2u * kOne - o)) >> 32;                              /* 1 - e^2 */
    const uint32_t g  = (uint32_t)((((b >> 4) * o) >> 32) >> 1);                  /* b (1 - e) / 2 */
    const uint32_t r  = recip(m - mulh(m, g));                                    /* e (2 - b (1 - e)) x 2^n, x 2^30 */
    const uint64_t w = b < kOne ? (b * a2) >> 32 : (((b >> 4) * a2) >> 32) << 4;
    const uint32_t v = logMove(((w * (r >> 4)) >> 26) << n, s.uv64);
    const uint32_t c = (v < ad ? v : ad) + (all - ad);
    return d < 0 ? -(int32_t)c : (int32_t)c;
}

/* d x b, b x 2^36 */
inline int32_t part(int32_t d, uint64_t b) { return (int32_t)(((int64_t)d * (int64_t)(b >> 4) + (1ll << 31)) >> 32); }

/* k (1 - e^(-V / k)) in uV x 64. perUv: 2^52 x log2 e / k in uV; top: k in uV x 64 */
inline int32_t bend(int32_t uv, uint32_t perUv, uint32_t top)
{
    if (uv <= 0) {
        return uv * 64;
    }
    uint32_t m, n;
    return (int32_t)((fall((uint32_t)(((uint64_t)(uint32_t)uv * perUv) >> 25), m, n) * top) >> 32);
}

inline int32_t square(int32_t uv)   /* V^2 / 10 in uV x 64: 15.2 V gives 1.48e9 */
{
    return (int32_t)(((uint64_t)((int64_t)uv * uv) >> 12) * 112589991u >> 32);   /* 64 / 1e7 x 2^44 */
}

inline int32_t root(int32_t uv)   /* 10 (V / 10)^0.5 in uV x 64 */
{
    if (uv <= 0) {
        return 0;
    }
    uint64_t a = (uint64_t)(uint32_t)uv * 40960000000ull, r = 0u;
    for (uint64_t b = 1ull << 58; b != 0u; b >>= 2) {
        if (a >= r + b) {
            a -= r + b;
            r = (r >> 1) + b;
        } else {
            r >>= 1;
        }
    }
    return (int32_t)r;
}

/* the change of x^2 / 10 V over a move d that ends at x, all in uV x 64 */
inline int32_t squareMove(int32_t x, int32_t d)
{
    return (int32_t)((((int64_t)d * ((int64_t)x + x - d) >> 20) * 6872) >> 22);   /* 2^42 / 640e6 */
}

enum Curve : uint8_t { Straight, Square, Root, Bend2, Bend3, Bend5, kCurves };

inline int32_t curve(uint8_t g, int32_t uv)
{
    switch (g) {
    case Square: return square(uv);
    case Root:   return root(uv);
    case Bend2:  return bend(uv, 3248660424u, 128000000u);
    case Bend3:  return bend(uv, 2165773616u, 192000000u);
    case Bend5:  return bend(uv, 1299464170u, 320000000u);
    default:     return uv * 64;
    }
}

/* 1 / (1 + e^(-d / w)) x 2^30. perUv: 2^48 x log2 e / w in uV */
inline int32_t sigmoid(int32_t d, uint32_t perUv)
{
    const uint64_t t = ((uint64_t)(d < 0 ? 0u - (uint32_t)d : (uint32_t)d) * perUv) >> 21;
    if (t >= (30ull << 27)) {
        return d < 0 ? 0 : 1 << 30;
    }
    uint32_t m, n;
    (void)fall((uint32_t)t, m, n);
    const int32_t r = (int32_t)recip((1u << 30) + ((m >> 1) >> n));
    return d < 0 ? (1 << 30) - r : r;
}

/* A Bent unit's speed over the last dtUs: dt / t x e^E x 2^40. d and v (OUT+ lately less now) in uV x 64 */
inline uint64_t hurry(const Bent &s, int32_t uv, int32_t d, int32_t v, uint32_t dtUs)
{
    const int32_t one = 64 * 50000, sd = d > one ? one : d < -one ? -one : d;   /* the sign, soft within 50 mV */
    const int64_t e = ((int64_t)s.cu * uv + (int64_t)s.cd * ((d < 0 ? -(int64_t)d : (int64_t)d) >> 6) + (int64_t)s.cs * sd + (int64_t)s.cv * (v >> 6)) >> 21;
    const int32_t l = (int32_t)(e > kBentMax ? kBentMax : e < -kBentMax ? -kBentMax : e);   /* log2, x 2^26: +-17.3 fits */
    const int32_t up = (l + (1 << 26) - 1) >> 26;
    uint32_t      m, n;
    (void)fall((uint32_t)(((int64_t)up << 27) - 2 * (int64_t)l), m, n);   /* 0 to under 1: n is 0 */
    const uint64_t a = ((uint64_t)s.per * m) >> 11;          /* x 2^20 */
    return up >= 0 ? ((a << up) >> 20) * dtUs : ((a >> -up) * dtUs) >> 20;
}

/* What a reset must not lose: the units of 2.5 s and slower. The faster ones are at rest again within a stop. */
constexpr uint32_t kSlowPer = 439805u;   /* 2^40 / 2.5 s in us */
constexpr bool slow(uint32_t per) { return per < kSlowPer; }
constexpr uint8_t slowCount()
{
    uint8_t n = kNM;
    for (const Lag &u : kLag) { n = (uint8_t)(n + slow(u.per)); }
    for (const Creep &u : kCreep) { n = (uint8_t)(n + slow(u.per)); }
    for (const Worn &u : kWorn) { n = (uint8_t)(n + slow(u.per)); }
    for (const Play &u : kPlay) { n = (uint8_t)(n + slow(u.perY) + slow(u.per)); }
    for (const Trap &u : kTrap) { n = (uint8_t)(n + (slow(u.perC) || slow(u.perE))); }
    for (const Bent &u : kBent) { n = (uint8_t)(n + 1 + slow(u.perV)); }
    return n;
}
struct Slow {   /* the upper 16 bits of each: 1 mV steps, under 0.1 nA for these units */
    uint16_t v[(slowCount() + 1u) & ~1u];
};

struct Model {
    int32_t  lag[kNL], cr[kNC], worn[kNA], y[kNP], play[kNP];   /* uV x 64 */
    int32_t  trap[kNT];    /* x 2^30 */
    int32_t  bent[kNB], late[kNB];   /* uV x 64; late: OUT+ lately */
    uint32_t moved[kNM];   /* volts OUT+ moved, fading, uV */
    int32_t  sh[kNR];      /* m / (m + aa) - 0.5, x 2^30 */
    int32_t  lastUv;       /* 10 ms ago */
    uint32_t tickUs;

    /* At rest at this voltage. */
    PA_COLD_OWN("creep.rest") void rest(int32_t uv)   /* once, after a start */
    {
        for (uint8_t k = 0u; k < kNL; k++) { lag[k] = curve(kLag[k].g, uv); }
        for (uint8_t k = 0u; k < kNC; k++) { cr[k] = curve(kCreep[k].g, uv); }
        for (uint8_t k = 0u; k < kNA; k++) { worn[k] = curve(kWorn[k].g, uv); }
        for (uint8_t k = 0u; k < kNP; k++) { y[k] = uv * 64; play[k] = curve(kPlay[k].g, uv); }
        for (uint8_t k = 0u; k < kNT; k++) { trap[k] = sigmoid(uv - kTrap[k].vj, kTrap[k].perUv); }
        for (uint8_t k = 0u; k < kNB; k++) { bent[k] = curve(kBent[k].g, uv); late[k] = uv * 64; }
        for (uint8_t k = 0u; k < kNM; k++) { moved[k] = 0u; }
        for (uint8_t k = 0u; k < kNR; k++) { sh[k] = -(1 << 29); }
        lastUv = uv;
        tickUs = 0u;
    }

    /* The retained copy: kSlowAt names the words, for both directions */
    void     keep(Slow &s) const;
    PA_COLD_INL void back(const Slow &s);   /* after rest() */

    void tick(int32_t uv)
    {
        const uint32_t d = uv > lastUv ? (uint32_t)(uv - lastUv) : (uint32_t)(lastUv - uv);
        lastUv = uv;
        for (uint8_t k = 0u; k < kNM; k++) {
            moved[k] -= (uint32_t)(((uint64_t)moved[k] * (share(kMemPer[k], tickUs) >> 4)) >> 32);
            if (d > (uint32_t)kMovedUv && moved[k] < 4000000000u) {
                moved[k] += d;
            }
        }
        tickUs = 0u;
        for (uint8_t k = 0u; k < kNR; k++) {   /* 0.5 - aa / (m + aa) */
            uint64_t s = (uint64_t)moved[kPair[k].mem] + kPair[k].aa;
            uint8_t  n = 0u;
            while (s >= (1ull << 31)) { s >>= 1; n++; }
            uint32_t x = (uint32_t)s;
            uint8_t  up = 0u;
            while (x < (1u << 30)) { x <<= 1; up++; }
            /* aa / s = aa x r x 2^up / 2^(60 + n) */
            sh[k] = (1 << 29) - (int32_t)((((uint64_t)kPair[k].aa * recip(x)) >> (30u - up)) >> n);
        }
    }

    /* OUT+ over the last dtUs; the charge all units took, nF x uV = fC. */
    int64_t step(int32_t uv, uint32_t dtUs)
    {
        int32_t g[kCurves];
        for (uint8_t k = 0u; k < kCurves; k++) {
            g[k] = curve(k, uv);
        }
        tickUs += dtUs;
        if (tickUs >= kTickUs) {
            tick(uv);
        }
        int64_t q = 0;   /* uV x 64 x nF x 256 */
        for (uint8_t k = 0u; k < kNL; k++) {
            const int32_t d = part(g[kLag[k].g] - lag[k], share(kLag[k].per, dtUs));
            lag[k] += d;
            q += (int64_t)d * kLag[k].w;
        }
        for (uint8_t k = 0u; k < kNC; k++) {
            const int32_t d = move(g[kCreep[k].g] - cr[k], share(kCreep[k].per, dtUs), kCreep[k]);
            cr[k] += d;
            q += (int64_t)d * kCreep[k].w;
        }
        for (uint8_t k = 0u; k < kNA; k++) {
            const int32_t d = part(g[kWorn[k].g] - worn[k], share(kWorn[k].per, dtUs));
            worn[k] += d;
            q += (((int64_t)d * kWorn[k].w >> 16) * sh[kWorn[k].pair]) >> 14;
        }
        for (uint8_t k = 0u; k < kNP; k++) {
            const int32_t u = uv * 64, lo = u - kPlay[k].r, hi = u + kPlay[k].r;
            int32_t       z = y[k] < lo ? lo : y[k] > hi ? hi : y[k];
            z += part(u - z, share(kPlay[k].perY, dtUs));
            y[k] = z;
            const int32_t d = part((kPlay[k].g == Straight ? z : curve(kPlay[k].g, z >> 6)) - play[k], share(kPlay[k].per, dtUs));
            play[k] += d;
            q += (int64_t)d * kPlay[k].w;
        }
        for (uint8_t k = 0u; k < kNB; k++) {
            const int32_t w = g[kBent[k].g] - bent[k];
            const int32_t d = part(w, shareOf(hurry(kBent[k], uv, w, late[k] - uv * 64, dtUs)));
            bent[k] += d;
            late[k] += part(uv * 64 - late[k], share(kBent[k].perV, dtUs));
            q += (int64_t)(kBent[k].sq ? squareMove(bent[k], d) : d) * kBent[k].w;
        }
        int64_t t = 0;
        for (uint8_t k = 0u; k < kNT; k++) {
            const int32_t  s   = sigmoid(uv - kTrap[k].vj, kTrap[k].perUv);
            const uint32_t per = (uint32_t)(((uint64_t)kTrap[k].perC * (uint32_t)s + (uint64_t)kTrap[k].perE * (uint32_t)((1 << 30) - s)) >> 30);
            const int32_t  d   = part(sigmoid(uv - kTrap[k].vt, kTrap[k].perUv) - trap[k], share(per, dtUs));
            trap[k] += d;
            t += (int64_t)d * kTrap[k].w;
        }
        return (q + (t >> 8)) >> 14;
    }
};

/* Where the units of Slow stand in Model, in words, in the order they are kept */
struct SlowAt {
    uint8_t w[slowCount()];
};
constexpr SlowAt slowAt()
{
    SlowAt  t{};
    uint8_t n = 0u, at = 0u;
    for (const Lag &u : kLag) { if (slow(u.per)) { t.w[n++] = at; } at++; }
    for (const Creep &u : kCreep) { if (slow(u.per)) { t.w[n++] = at; } at++; }
    for (const Worn &u : kWorn) { if (slow(u.per)) { t.w[n++] = at; } at++; }
    for (const Play &u : kPlay) { if (slow(u.perY)) { t.w[n++] = at; } if (slow(u.per)) { t.w[n++] = (uint8_t)(at + kNP); } at++; }
    at = (uint8_t)(at + kNP);
    for (const Trap &u : kTrap) { if (slow(u.perC) || slow(u.perE)) { t.w[n++] = at; } at++; }
    for (const Bent &u : kBent) { t.w[n++] = at; if (slow(u.perV)) { t.w[n++] = (uint8_t)(at + kNB); } at++; }
    at = (uint8_t)(at + kNB);
    for (uint8_t k = 0u; k < kNM; k++) { t.w[n++] = at++; }
    return t;
}
constexpr SlowAt kSlowAt = slowAt();
static_assert(offsetof(Model, lag) == 0u && offsetof(Model, trap) == 4u * (kNL + kNC + kNA + 2u * kNP) &&
              offsetof(Model, moved) == offsetof(Model, trap) + 4u * (kNT + 2u * kNB), "slowAt() counts the words of Model");

inline void Model::keep(Slow &s) const
{
    const uint32_t *const m = reinterpret_cast<const uint32_t *>(this);
    s.v[count(s.v) - 1u] = 0u;
    for (uint8_t k = 0u; k < slowCount(); k++) { s.v[k] = (uint16_t)(m[kSlowAt.w[k]] >> 16); }
}
inline void Model::back(const Slow &s)
{
    uint32_t *const m = reinterpret_cast<uint32_t *>(this);
    for (uint8_t k = 0u; k < slowCount(); k++) { m[kSlowAt.w[k]] = ((uint32_t)s.v[k] << 16) | 0x8000u; }
    for (uint8_t k = 0u; k < kNP; k++) {
        if (!slow(kPlay[k].per)) { play[k] = curve(kPlay[k].g, y[k] >> 6); }   /* fast: has followed y */
    }
}

}  // namespace CreepLogic
