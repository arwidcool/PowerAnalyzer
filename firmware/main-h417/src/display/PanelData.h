#pragma once
// PanelData - what the graph and the statistics pages keep. PORTABLE.
// The graph's windows are the app's: 200 ms, 2 s, 20 s, 10 min. The first three are drawn from the 1 ms steps, a ring
// each (CFG_UI_FINE_*, 18 bytes a point: mean, and the lowest and highest single reading in it). Without steps, and for 10 min, from the readings:
// CFG_UI_TREND_N of 0.1 s, CFG_UI_TREND_MID_N of 0.2 s and CFG_UI_TREND_SLOW_N of 2.5 s, 24 bytes each.
// Statistics: the same windows from the readings, the whole run from full sums. While the steps come, the lowest and highest of
// a reading are of single samples too. Power has no samples of its own: single currents times the voltage of their ms.

#include <stdint.h>

#include "shared_ui.hpp"

namespace PanelData {

enum Q : uint8_t { kI = 0, kV, kP };

struct Point {
    uint32_t v;              // uV
    uint32_t top;            // bits 16..19 of each q, from bit 24 its sign, bit 30: no current, bit 31: nothing at all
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

constexpr uint8_t kWindows = 4, kFine = 3;       // 200 ms, 2 s, 20 s, 10 min; the first kFine have the 1 ms steps
constexpr uint8_t kRun = kWindows;               // stat(): everything since the last reset
uint32_t spanMs(uint8_t win);

// The trigger: each window goes on until the event sits pre % from its left, then it stands still. The two short ones
// stand still at once: the trigger is seen up to 0.1 s late, so no place is marked in them.
void hold(uint8_t pre);
void live();                                     // go on; a window that stood still starts empty
void pause();                                    // every window stands still now
void resume(uint32_t ms);                        // go on after ms: the paused time stays empty, what was before stays
bool held(uint8_t win);                          // stands still
int  mark(uint8_t win);                          // the event's place in 1/1000 of the window from its left, -1 = none

/* A window's points, oldest first. fine: from the 1 ms steps (win < kFine). */
uint16_t count(uint8_t win, bool fine);
uint32_t pointMs(uint8_t win, bool fine);
struct Sample {
    int32_t  lo, hi, mean;                       // keys, see nano()
    uint32_t ago;                                // ms from the point's middle to now
};
/* A window's samples, oldest first: while (w.next(s)) if (w.ok) ... */
class Walk {
public:
    Walk(uint8_t win, bool fine, Q q);
    bool next(Sample &s);
    bool ok;                                     // the sample has a value, else only s.ago
private:
    uint8_t  win_, q_;
    bool     fine_, newest_;
    uint16_t at_, left_;                         // left_: whole points to come
    uint32_t ago_;
};
constexpr uint8_t kKeyBits = 10u;                // of a current or power key: 5 bits exponent over 10 of mantissa, voltage 256 uV
int64_t nano(int32_t key, Q q);                  // keys are in the order of the values
int32_t key(int64_t nano, Q q);
int64_t nano(const Point &p, Q q, uint8_t which);   // which 0 mean, 1 lowest, 2 highest; or kNone
const Point &at(uint8_t win, uint16_t k);        // the readings of a window, k 0 = oldest, count(win, false) - 1 = newest

/* The 1 ms steps. */
void step(const UiShare::Ms &m);
void gap(uint32_t ms);                           // nothing came for this long

/* scope 0..kWindows-1: that window's time, kRun: the run. ms: the time the mean covers, 0 without a value. */
Stat stat(uint8_t scope, Q q, uint32_t *ms = nullptr);

// 5-bit exponent, the rest mantissa with its first bit left out
uint32_t pack(uint64_t x, uint8_t bits);
uint64_t unpack(uint32_t x, uint8_t bits);

}  // namespace PanelData
