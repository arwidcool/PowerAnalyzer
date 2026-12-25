#pragma once
// PanelData - what the graph and the statistics pages keep of the 100 ms readings. PORTABLE.
// Graph: CFG_UI_TREND_N of 0.1 s (10 s), CFG_UI_TREND_MID_N of 0.2 s (60 s), CFG_UI_TREND_SLOW_N of 2.5 s (10 min), 24 bytes each.
// The 10 s graph's line: lowest and highest 1 ms step of every CFG_UI_FINE_MS, CFG_UI_FINE_N of them, 12 bytes each.
// Statistics: 1 s, 10 s and 60 s from the same readings, the run from full sums.

#include <stdint.h>

#include "shared_ui.hpp"

namespace PanelData {

enum Q : uint8_t { kI = 0, kV, kP };

struct Point {
    uint32_t v;              // uV
    uint32_t top;            // bits 16..19 of each q, from bit 24 its sign, bit 30: no current
    uint16_t vr[2];          // lowest and highest, uV from the mean, packed to 16 bits (exact under 4 mV)
    uint16_t q[6];           // current, power: mean, lowest, highest, packed to 20 bits (1 in 65536)
};

constexpr int64_t kNone = INT64_MIN;   // a setpoint move took the whole time: no current, no power

struct Stat {
    int64_t mean, lo, hi;    // nano-units
};

struct Sum {                 // readings added up: uV, nA, nW
    uint64_t v;
    int64_t  i, p, iLo, iHi, pLo, pHi;
    uint32_t vLo, vHi, n, nI;           // nI: readings with a current
    void     clear();
    void     add(const UiShare::Reading &r, bool amp);
    Stat     stat(Q q) const;
};

void reset();
void add(const UiShare::Reading &r, bool amp);   // amp false: only its voltage counts

constexpr uint8_t kWindows = 3;
// The trigger: each window goes on until the event sits pre % from its left, then it stands still.
void hold(uint8_t pre);
void live();                                     // go on; a window that stood still starts empty
bool held(uint8_t win);                          // stands still
int  mark(uint8_t win);                          // the event's place, 0 = left end of the full window, -1 = none

uint16_t points(uint8_t win);                    // points a full window holds
uint16_t have(uint8_t win);                      // points there are
uint32_t value(uint8_t win);                     // changes with every point that shows in this window
const Point &at(uint8_t win, uint16_t k);        // k 0 = oldest there is, have() - 1 = newest
int64_t nano(const Point &p, Q q, uint8_t which);   // which 0 mean, 1 lowest, 2 highest; or kNone

/* The 1 ms steps. */
void     step(const UiShare::Ms &m);
void     gap(uint32_t ms);                       // nothing came for this long
uint16_t fineHave();                             // points there are, the newest one still filling
bool     fine(uint16_t k, Q q, uint16_t &lo, uint16_t &hi);   // k 0 = oldest; false: nothing there
int64_t  wide(uint16_t x);                          /* one of these in nano-units: sign, exponent, kFineBits */
constexpr uint8_t kFineBits = 10u;
uint32_t fineAgo(uint16_t k);                    // ms from its middle to now
int64_t  fineTop(Q q);                           // the highest there is, 0 without one

Stat stat(uint8_t time, Q q);                    // time 0..3: 1 s, 10 s, 60 s, the run

// 5-bit exponent, the rest mantissa with its first bit left out
uint32_t pack(uint64_t x, uint8_t bits);
uint64_t unpack(uint32_t x, uint8_t bits);

}  // namespace PanelData
