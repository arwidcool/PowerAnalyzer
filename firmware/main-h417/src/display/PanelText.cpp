#include "PanelText.h"

#include "div64.h"

namespace PanelText {

namespace {
const uint16_t kPow[5] = {1u, 10u, 100u, 1000u, 10000u};
const char *const kUnits[][4] = {
    {"A", "mA", "\xC2\xB5" "A", "nA"},     {"V", "mV", "\xC2\xB5" "V", "nV"},     {"W", "mW", "\xC2\xB5" "W", "nW"},
    {"C", "mC", "\xC2\xB5" "C", "nC"},     {"J", "mJ", "\xC2\xB5" "J", "nJ"},     {"Ah", "mAh", "\xC2\xB5" "Ah", "nAh"},
    {"Wh", "mWh", "\xC2\xB5" "Wh", "nWh"},
};

}  // namespace

uint64_t roundDiv10(uint64_t x, uint8_t p)
{
    if (p == 0u) {
        return x;
    }
    for (p--; p >= 4u; p = (uint8_t)(p - 4u)) {   // all but the last digit, cut; the last one rounds
        x = divSmall(x, 10000u);
    }
    x = divSmall(x, kPow[p]);
    return divSmall(x + 5u, 10u);
}

/* a current in LOW: whole nA to the nearest 5 (owner 12-30), by the rounding above: no divide of its own */
static uint64_t five(uint64_t x) { return roundDiv10(x * 2u, 1u) * 5u; }

uint64_t div64(uint64_t x, uint32_t d)
{
    uint64_t r = 0u;
    for (int8_t i = 0; i < 64; i++) {   // bit by bit: used a few times per reading, no __udivdi3
        r = (r << 1) | (x >> 63);
        x <<= 1;
        if (r >= d) {
            r -= d;
            x |= 1u;
        }
    }
    return x;
}

int64_t mean(int64_t sum, uint32_t n) { return sum < 0 ? -(int64_t)div64((uint64_t)-sum, n) : (int64_t)div64((uint64_t)sum, n); }

char *digits(char *end, uint64_t v)
{
    do {
        uint32_t r;
        v      = divSmall(v, 10u, &r);
        *--end = (char)('0' + r);
    } while (v != 0u);
    return end;
}

Val eng(int64_t nano, uint8_t d, Unit un)
{
    Val      r;
    uint64_t x = (uint64_t)(nano < 0 ? -nano : nano);
    if (nano < 0) {
        r.v.add('-');
    }
    if (x == 0u) {
        r.v.num(0u, (uint8_t)(d - 1u));
        r.u = kUnits[un][0];
        return r;
    }
    uint8_t  k    = 0u, p = 9u;                  // unit step, and its power of ten in nano-units
    uint32_t edge = 999500000u;                  // 0.9995 of the unit
    while (k < 3u && x < edge) {
        k++;
        p    = (uint8_t)(p - 3u);
        edge = k == 1u ? 999500u : 1000u;        // 0.9995 uA is under one nA step
    }
    uint8_t  n = 1u;                             // figures before the point
    uint64_t t = x;
    for (uint8_t i = 0u; i < 4u && (i != 0u || p > 0u); i++) {
        if (p > 4u) {
            t = divSmall(t, 10000u);
            p = (uint8_t)(p - 4u);
        } else {
            t = divSmall(t, kPow[p]);
            break;
        }
    }
    p = (uint8_t)(9u - 3u * k);
    for (uint64_t a = t; a >= 10u; a = divSmall(a, 10u)) {
        n++;
    }
    uint8_t dec = d > n ? (uint8_t)(d - n) : 0u;
    for (;;) {
        if (dec >= p) {                          // finer than one nano-unit: zeros
            uint64_t y = x;
            for (uint8_t i = p; i < dec; i++) {
                y *= 10u;
            }
            r.v.num(y, dec);
            break;
        }
        const uint64_t y = roundDiv10(x, (uint8_t)(p - dec));
        uint8_t        f = 0u;
        for (uint64_t a = y; a != 0u; a = divSmall(a, 10u)) {
            f++;
        }
        if (f > d && dec > 0u) {                 // rounded up into one more figure
            dec--;
            continue;
        }
        r.v.num(y, dec);
        break;
    }
    r.u = kUnits[un][k];
    return r;
}

Val current(int64_t na, uint8_t d, bool low)
{
    const uint64_t x = (uint64_t)(na < 0 ? -na : na);
    if (x >= 10000u) {                           // from 10 uA four figures are 10 nA or more
        return eng(na, d, kA);
    }
    const uint64_t y = low ? five(x) : roundDiv10(x, 1u) * 10u;   // nA
    if (y >= 10000u) {                           // rounded up to 10 uA
        return eng(na < 0 ? -10000 : 10000, d, kA);
    }
    Val r;
    if (na < 0 && y != 0u) {
        r.v.add('-');
    }
    r.v.num(low ? y : divSmall(y, 10u), low ? 3u : 2u);
    r.u = kUnits[kA][2];
    return r;
}

Val reading(int64_t na)
{
    const uint64_t x = (uint64_t)(na < 0 ? -na : na);
    uint8_t        k = 2u, dec = 3u;
    uint64_t       y = five(x);
    if (na < 0 && y >= 100000u) {                // room for the minus: five digits
        dec = 2u;
        y   = roundDiv10(x, 1u);
    }
    if (y >= (dec == 3u ? 1000000u : 100000u)) {   // 1 mA
        k   = 1u;
        dec = 3u;
        y   = roundDiv10(x, 3u);                 // 1 uA
        if (y >= 1000000u) {
            k   = 0u;
            dec = 4u;
            y   = roundDiv10(x, 5u);             // 100 uA
        }
    }
    Val r;
    if (na < 0 && y != 0u) {
        r.v.add('-');
    }
    r.v.num(y, dec);
    r.u = kUnits[kA][k];
    return r;
}

Val ranged(int64_t nano, uint8_t range, Unit un)
{
    if (range < 2u && un != kA) {
        return eng(nano, 4u, un);
    }
    const uint64_t x = (uint64_t)(nano < 0 ? -nano : nano);
    // the last digit, 10^k nano: LOW 5 nA (k 0, in fives), MID 0.1 uA or 1 uW, HIGH 10 uA or 10 uW
    uint8_t  k = range < 2u ? 0u : range == 2u ? (un == kA ? 2u : 3u) : 4u;
    uint64_t y = range < 2u ? five(x) : roundDiv10(x, k);
    if (range < 2u && nano < 0 && y >= 100000u) {   // room for the minus: 10 nA from 100 uA
        k = 1u;
        y = roundDiv10(x, k);
    }
    if (range < 2u && y >= (k == 0u ? 1000000u : 100000u)) {   // LOW over 1 mA
        k = 3u;
        y = roundDiv10(x, k);
    }
    static constexpr uint32_t kTen[10] = {1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u, 100000000u, 1000000000u};
    if (y >= kTen[9u - k]) {
        k = 5u;
        y = roundDiv10(x, k);
    }
    if (nano < 0 && y >= 100000u) {   // room for the minus: five digits
        y = roundDiv10(x, ++k);
    }
    // the unit by size: 10^e nano
    const uint8_t e = y >= kTen[9u - k] ? 9u : y >= kTen[6u - k] ? 6u : range >= 2u || y >= kTen[3u - k] ? 3u : 0u;
    Val r;
    if (nano < 0 && y != 0u) {
        r.v.add('-');
    }
    if (k > e) {
        y *= kTen[k - e];
    }
    r.v.num(y, k > e ? 0u : (uint8_t)(e - k));
    r.u = kUnits[un][(9u - e) / 3u];
    return r;
}

Val volt(uint64_t nano)
{
    Val r;
    if (nano < 9999950000ull) {
        r.v.num(roundDiv10(nano, 5u), 4u);
    } else {
        r.v.num(roundDiv10(nano, 6u), 3u);
    }
    r.u = "V";
    return r;
}

Val amp(uint32_t ua)
{
    Val r;
    if (ua < 999950u) {
        r.v.num((ua + 50u) / 100u, 1u);
    } else {
        r.v.num((ua + 500u) / 1000u);
    }
    r.u = "mA";
    return r;
}

void strip(Str<16> &s)
{
    bool dot = false;
    for (uint8_t i = 0u; i < s.n; i++) {
        dot |= s.s[i] == '.';
    }
    while (dot && s.n > 1u && s.s[s.n - 1u] == '0') {
        s.n--;
    }
    if (dot && s.s[s.n - 1u] == '.') {
        s.n--;
    }
    s.s[s.n] = '\0';
}

}  // namespace PanelText
