#pragma once
// PanelText - numbers as the front panel shows them (SMU/mockups/front-panel/ui.js: eng, volt, amp). PORTABLE.
// Whole numbers only, no printf. Every value comes in nano-units: nV, nA, nW, nC, nJ.

#include <stdint.h>

namespace PanelText {

// A short string that cuts instead of running over.
template <unsigned N>
struct Str {
    char    s[N];
    uint8_t n;
    Str() : n(0) { s[0] = '\0'; }
    Str(const char *a) : n(0) { s[0] = '\0'; add(a); }
    Str &add(char c)
    {
        if (n + 1u < N) {
            s[n++] = c;
            s[n]   = '\0';
        }
        return *this;
    }
    Str &add(const char *a)
    {
        while (*a != '\0' && n + 1u < N) {
            s[n++] = *a++;
        }
        s[n] = '\0';
        return *this;
    }
    // v / 10^dec with dec decimals
    Str &num(uint64_t v, uint8_t dec = 0u);
    Str &two(uint32_t v) { return add((char)('0' + v / 10u % 10u)).add((char)('0' + v % 10u)); }
};
using Text = Str<40>;

struct Val {
    Str<16>     v;
    const char *u;
};

uint64_t roundDiv10(uint64_t x, uint8_t p);        // x / 10^p, rounded half up
uint64_t div64(uint64_t x, uint32_t d);            // exact, any 32-bit divisor
int64_t  mean(int64_t sum, uint32_t n);

enum Unit : uint8_t { kA = 0, kV, kW, kC, kJ, kAh, kWh };
Val  eng(int64_t nano, uint8_t digits, Unit u);    // "4.198 mA": digits figures, the unit scaled
Val  current(int64_t na, uint8_t digits, bool low = true);   // as eng, never under uA; last digit 5 nA in LOW (owner 12-30), 10 nA with MID or HIGH fixed
Val  reading(int64_t na);                     // a measured current: 0.00-999.99 uA, 1.000-999.999 mA, 1.0000 A (owner 12-22), under 1 mA in 5 nA (owner 12-30)
Val  ranged(int64_t nano, uint8_t range, Unit u);   // as much as the range resolves 10 times a second (owner 12-25): LOW 5 nA (owner 12-30), MID 0.1 uA, HIGH 10 uA, from 1 A 1.0000 A; nA, uA, mA or A by size
Val  volt(uint64_t nano);                          // "3.3000", from 10 V "12.000"
Val  amp(uint32_t ua);                             // always mA: "500.0", from 1 A "1000"
void strip(Str<16> &s);                            // "15.000" -> "15"
char *digits(char *end, uint64_t v);               // decimal digits before end, returns the first

template <unsigned N>
Str<N> &Str<N>::num(uint64_t v, uint8_t dec)
{
    char  b[24];
    char *e = b + sizeof(b) - 1;
    *e      = '\0';
    char *p = digits(e, v);
    while (e - p <= dec) {
        *--p = '0';
    }
    while (p < e) {
        add(*p++);
        if (dec != 0u && e - p == dec) {
            add('.');
        }
    }
    return *this;
}

}  // namespace PanelText
