#include "board/Cal.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/Adc51701.h"
#include "board/CalMath.h"
#include "board/CapLogic.h"
#include "board/CapModel.h"
#include "board/Ads1115.h"
#include "board/Eeprom.h"
#include "board/I2c4.h"
#include "board/Ovp.h"
#include "board/Relay.h"
#include "board/Retain.h"
#include "board/Setpoints.h"
#include "board/SelfTest.h"
#include "board/Settings.h"
#include "board/SourceEnable.h"
#include "board/Store.h"
#include "board_faults.h"
#include "net/Scpi.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Fmt.h"

#include "fixmath.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"

namespace {

using CalMath::Lin;
using CalMath::kOne;
using CalMath::lin;

constexpr uint32_t kIsetUa[5] = {1000u, 10000u, 100000u, 1000000u, 3000000u};

struct Data {
    uint32_t date;                          /* yyyymmdd of the last guided calibration, 0 = none */
    Lin      vset;
    Lin      ldo;
    Lin      ads[4];
    Lin      cur[3];
    int32_t  iset[5];                       /* measured uA minus kIsetUa */
    uint16_t zlN;
    uint16_t pad;
    uint16_t zlV[CFG_CAL_ZL_MAX];           /* OUT+ of each point, mV */
    int16_t  zl[3][CFG_CAL_ZL_MAX];         /* CFG_CAL_ZL_UNIT_NA, high CFG_CAL_ZL_UNIT_HI_NA */
};
static_assert(sizeof(Data) + 16u <= CFG_STORE_BUF, "cal record outgrew the store buffer");

struct VTab {
    Lin      of;                            /* the vset line it was made on: another line switches it off */
    uint16_t n;                             /* CFG_VTAB_N = in use, 0 = off */
    uint16_t pad;
    int16_t  uv[CFG_VTAB_N];
    int16_t  pad2;
};
static_assert(sizeof(VTab) + 16u <= CFG_VTAB_ADDR_B - CFG_VTAB_ADDR_A, "voltage table copies overlap");
static_assert(CFG_VTAB_ADDR_B + sizeof(VTab) + 16u <= CFG_EEPROM_SCRATCH, "voltage table runs into the test area");

struct ATab {
    Lin      of;                            /* line of the streaming slow ADC: it loads the divider, 1 % under single readings [V] */
    uint16_t n;
    uint16_t pad;
    int16_t  uv[CFG_ATAB_N];
};
static_assert(sizeof(ATab) + 16u <= CFG_ATAB_ADDR_B - CFG_ATAB_ADDR_A, "readback table copies overlap");
static_assert(CFG_VTAB_ADDR_B + sizeof(VTab) + 16u <= CFG_ATAB_ADDR_A, "tables overlap");
static_assert(CFG_ATAB_ADDR_B + sizeof(ATab) + 16u <= CFG_EEPROM_SCRATCH, "readback table runs into the test area");

static_assert(CFG_CAL_ADDR_A + CFG_STORE_BUF <= CFG_LTAB_ADDR_A && CFG_LTAB_ADDR_A + sizeof(ATab) + 16u <= CFG_CAL_ADDR_B, "fast readback table A");
static_assert(CFG_CAL_ADDR_B + CFG_STORE_BUF <= CFG_LTAB_ADDR_B && CFG_LTAB_ADDR_B + sizeof(ATab) + 16u <= CFG_SET_ADDR_A, "fast readback table B");

struct CTab {
    Lin      of;                            /* not used: same head as the others, for cmdTab */
    uint16_t n;
    uint16_t pad;
    int16_t  nf[CapLogic::kNf];
};
static_assert(CFG_LTAB_ADDR_A + sizeof(ATab) + 16u <= CFG_CTAB_ADDR_A && CFG_CTAB_ADDR_A + sizeof(CTab) + 16u <= CFG_CAL_ADDR_B, "capacitor model A");
/* LOW zero fine table: what the shown current still reads at each zero-load point with nothing connected, measured
 * from long means of the user's own reading, up and down. 1 nA steps: the main table holds 16 nA */
struct ZTab {
    uint16_t n;
    int16_t  f[CFG_CAL_ZF_N];
};
/* LOW zero arch table: what the line between two zero-load points leaves, per segment (sag, skew), CFG_CAL_ZARC_UNIT_NA */
struct ZArc {
    uint16_t n;
    int8_t   a[2u * CFG_CAL_ZF_N];
};
static_assert(CFG_ZARC_ADDR_A + sizeof(ZArc) + 16u <= CFG_ZARC_ADDR_B && CFG_ZARC_ADDR_B + sizeof(ZArc) + 16u <= CFG_CAL_ADDR_A, "arch");
static_assert(CFG_CAL_ADDR_A + sizeof(Data) + 16u <= CFG_ZTAB_ADDR_A && CFG_ZTAB_ADDR_A + sizeof(ZTab) + 16u <= CFG_LTAB_ADDR_A, "fine A");
static_assert(CFG_CAL_ADDR_B + sizeof(Data) + 16u <= CFG_ZTAB_ADDR_B && CFG_ZTAB_ADDR_B + sizeof(ZTab) + 16u <= CFG_LTAB_ADDR_B, "fine B");
static_assert(CFG_LTAB_ADDR_B + sizeof(ATab) + 16u <= CFG_CTAB_ADDR_B && CFG_CTAB_ADDR_B + sizeof(CTab) + 16u <= CFG_SET_ADDR_A, "capacitor model B");

Data        s_d;
VTab        s_vt;
ATab        s_at;
ATab        s_lt;                           /* fast ADC, LDO_VOLT: what its line leaves, at OUT+. of: the ldo line it was made on */
CTab        s_ct;                           /* the output capacitor */
ZTab        s_zf;                           /* LOW zero, fine */
bool        s_zfOn;
ZArc        s_za;                           /* LOW zero, arches between the points */
bool        s_zaOn;
/* Live zero (LOW): what the board itself still draws after the tables, learned while K1 is open, when nothing can
 * reach the posts, so the true current is 0. One value per range for every voltage, nA x 256, RAM only: the draw moves
 * 40-200 nA as a whole between power-ups and over minutes, while its shape over 0.5-15 V stays (flat within 20 nA after
 * the fine table) [V] 26.140, zfcal-4/5. Per voltage point it held the soak of whatever step came last (12 V +200) [V] 26.157. */
uint32_t    s_zliveN;   /* steps learned, for 'cal show zl' */
int32_t     s_zlive[3];   /* per range, nA x 256 (zeroLoadNa is nA in every range) */
uint32_t    s_zlN[3];     /* steps per range, up to CFG_ZLIVE_FAST_N: a plain mean until then */
int32_t    *s_zlKeep;     /* the retain block's copy, with its steps */
uint32_t   *s_zlKeepN;

int32_t zeroLiveNa(uint8_t r, uint32_t) { return s_zlive[r] / 256; }
bool        s_ctOn;                         /* derived */
bool        s_ltOn;                         /* derived */
bool        s_atOn;                         /* derived */
bool        s_vtOn;                         /* derived */
Lin         s_vinv;                         /* derived: inverse of s_d.vset */
int32_t     s_isetG[4];                     /* derived: Q24 slope minus 1.0 of each ISET segment, asked per measured */
Store::Rec  s_rec = {{CFG_CAL_ADDR_A, CFG_CAL_ADDR_B}, CFG_CAL_MAGIC, CFG_CAL_VER, sizeof(Data), (uint8_t *)&s_d, 0u, 0u,
                     Store::None};
Store::Rec  s_vrec = {{CFG_VTAB_ADDR_A, CFG_VTAB_ADDR_B}, CFG_VTAB_MAGIC, CFG_VTAB_VER, sizeof(VTab), (uint8_t *)&s_vt, 0u, 0u,
                      Store::None};
Store::Rec  s_arec = {{CFG_ATAB_ADDR_A, CFG_ATAB_ADDR_B}, CFG_ATAB_MAGIC, CFG_VTAB_VER, sizeof(ATab), (uint8_t *)&s_at, 0u, 0u,
                      Store::None};
Store::Rec  s_lrec = {{CFG_LTAB_ADDR_A, CFG_LTAB_ADDR_B}, CFG_LTAB_MAGIC, CFG_VTAB_VER, sizeof(ATab), (uint8_t *)&s_lt, 0u, 0u,
                      Store::None};
Store::Rec  s_crec = {{CFG_CTAB_ADDR_A, CFG_CTAB_ADDR_B}, CFG_CTAB_MAGIC, CFG_VTAB_VER, sizeof(CTab), (uint8_t *)&s_ct, 0u, 0u,
                      Store::None};
Store::Rec  s_zrec = {{CFG_ZTAB_ADDR_A, CFG_ZTAB_ADDR_B}, CFG_ZTAB_MAGIC, CFG_VTAB_VER, sizeof(ZTab), (uint8_t *)&s_zf, 0u, 0u,
                      Store::None};
Store::Rec  s_zarec = {{CFG_ZARC_ADDR_A, CFG_ZARC_ADDR_B}, CFG_ZARC_MAGIC, CFG_VTAB_VER, sizeof(ZArc), (uint8_t *)&s_za, 0u, 0u,
                       Store::None};
bool        s_calDone;
int32_t     s_az[3];                        /* auto-zero: moves the zero-load curve. nA, high uA */

void zlJumpFind();

PA_COLD void derive()
{
    zlJumpFind();
    s_vinv = CalMath::inverse(s_d.vset);
    CalMath::isetSegments(kIsetUa, s_d.iset, s_isetG);
    s_vtOn = s_vt.n == CFG_VTAB_N && s_vt.of.dg == s_d.vset.dg && s_vt.of.o == s_d.vset.o;
    s_atOn = s_at.n == CFG_ATAB_N;
    s_ltOn = s_lt.n == CFG_ATAB_N && s_lt.of.dg == s_d.ldo.dg && s_lt.of.o == s_d.ldo.o;
    s_ctOn = s_ct.n == CapLogic::kNf;
    s_zfOn = s_zf.n == s_d.zlN && s_d.zlN <= CFG_CAL_ZF_N;
    s_zaOn = s_zfOn && s_za.n == s_d.zlN;
}

/* Zero-load points, mV. The INA240 input current bends from 2.4 V and jumps 45 uA in LOW near 3.284 V, where OUT+ passes
 * their +3.3 V supply, then falls back 7 uA by 3.31 V [V] 26.132: points 3 to 5 mV apart there. */
PA_COLD void zlPoints()
{
    static PA_COLD_DATA const uint16_t kV[] = {0u, 500u, 1000u, 1500u, 2000u, 2400u, 2500u, 2600u, 2700u, 2800u, 2900u, 3000u,
                                               3100u, 3200u, 3250u, 3280u, 3283u, 3286u, 3290u, 3295u, 3300u, 3310u, 3320u,
                                               3350u, 3400u, 3600u, 4000u, 4500u, 4800u};
    memset(s_d.zl, 0, sizeof(s_d.zl));
    uint16_t n = 0u;
    for (const uint16_t v : kV) s_d.zlV[n++] = v;
    for (uint16_t v = 5000u; v <= 15000u; v += 500u) s_d.zlV[n++] = v;
    s_d.zlV[n++] = CFG_VOUT_MAX_MV;
    s_d.zlN      = n;
}

PA_COLD void setDefaults()
{
    memset(s_az, 0, sizeof(s_az));
    memset(&s_d, 0, sizeof(s_d));
    memset(&s_vt, 0, sizeof(s_vt));
    memset(&s_at, 0, sizeof(s_at));
    memset(&s_lt, 0, sizeof(s_lt));
    memset(&s_ct, 0, sizeof(s_ct));
    memset(&s_zf, 0, sizeof(s_zf));
    memset(s_zlive, 0, sizeof(s_zlive));
    zlPoints();
    derive();
}

constexpr int32_t zlUnit(uint8_t r) { return r == 2u ? CFG_CAL_ZL_UNIT_HI_NA : CFG_CAL_ZL_UNIT_NA; }

/* LOW's bias jumps 45 uA when OUT+ passes the INA's supply. Between about 3.284 and 3.296 V either state holds, and which
 * one depends on how OUT+ got there (a step's overshoot flips it) [V] 26.134. The table holds both sides; the state is
 * read from the current: in the band a step of the jump's size in LOW is the INA, not the load. */
uint16_t s_zlJ = 0xFFFFu;   /* LOW table segment with the jump, 0xFFFF none */
bool     s_zlHi;            /* the INA is on the high side of the jump */
int32_t  s_zlRef;            /* LOW current when last settled, nA */
bool     s_zlRefOk;
uint32_t s_zlUv;             /* OUT+, smoothed over the 1 ms steps */
uint16_t s_zlQuiet;          /* settled LOW steps in a row */
int32_t  s_zlD;              /* last in-band change against the reference, nA */
uint16_t s_zlFlips;          /* flips read, for 'cal show zl' */
uint32_t s_zlSeen[3];        /* steps seen, in LOW, settled: for 'cal show zl' */

PA_COLD void zlJumpFind()
{
    s_zlJ = 0xFFFFu;
    const uint16_t n = s_d.zlN > CFG_CAL_ZL_MAX ? 0u : s_d.zlN;
    for (uint16_t j = 0u; j + 1u < n; j++) {
        const int32_t d = ((int32_t)s_d.zl[Cal::Low][j + 1u] - s_d.zl[Cal::Low][j]) * CFG_CAL_ZL_UNIT_NA;
        if (d > CFG_CAL_ZL_JUMP_NA && (uint32_t)(s_d.zlV[j + 1u] - s_d.zlV[j]) <= CFG_CAL_ZL_JUMP_SPAN_MV) {
            s_zlJ = j;
            return;
        }
    }
}

/* every 1 ms step: OUT+ mean and LOW's current (all samples in LOW) */
void zlJumpSeeIn(int32_t na, uint32_t uv, bool low)
{
    s_zlSeen[0]++;
    if (s_zlJ == 0xFFFFu) {
        return;
    }
    const uint32_t a0 = s_d.zlV[s_zlJ] * 1000u, a1 = s_d.zlV[s_zlJ + 1u] * 1000u;
    s_zlSeen[1] += low ? 1u : 0u;
    s_zlUv = s_zlUv == 0u ? uv : (uint32_t)((int32_t)s_zlUv + (((int32_t)uv - (int32_t)s_zlUv) >> CFG_CAL_ZL_UV_SMOOTH));
    const uint32_t du = uv > s_zlUv ? uv - s_zlUv : s_zlUv - uv;   /* 1 ms means near 3.3 V scatter more than 0.5 mV */
    if (!low || du > CFG_CAL_ZL_STILL_UV) {
        s_zlQuiet = 0u;   /* moving or out of LOW: an overshoot alone does not say which side the INA took */
        return;
    }
    if (s_zlQuiet < CFG_CAL_ZL_SETTLE_STEPS) {
        s_zlQuiet++;
        return;
    }
    s_zlSeen[2]++;
    const int32_t j = ((int32_t)s_d.zl[Cal::Low][s_zlJ + 1u] - s_d.zl[Cal::Low][s_zlJ]) * CFG_CAL_ZL_UNIT_NA;
    const uint32_t us = s_zlUv;   /* smoothed: single readings scatter 2 mV, enough to cross the band edge [V] 26.134 */
    if (us >= a1 + CFG_CAL_ZL_BAND_UP_UV || us + CFG_CAL_ZL_BAND_DOWN_UV < a0) {
        const bool hi = us >= a1;   /* settled outside the band: one side only */
        if (hi != s_zlHi) {
            na += hi ? -j : j;   /* this reading still used the old side */
            s_zlHi = hi;
        }
        s_zlRef   = na;
        s_zlRefOk = true;
        return;
    }
    /* in the band the reference stays from before: the INA may flip during a step or seconds later [V] 26.134 */
    if (s_zlRefOk) {
        const int32_t d = na - s_zlRef, t = j / CFG_CAL_ZL_JUMP_TOL_DIV;
        s_zlD = d;
        if (!s_zlHi && d > j - t && d < j + t) {
            s_zlHi = true;
            s_zlFlips++;
        } else if (s_zlHi && d < -j + t && d > -j - t) {
            s_zlHi = false;
            s_zlFlips++;
        }
    }
}

/* OUT+ in uV: LOW's own draw is up to 10 nA per mV, so its table is read in uV and nA (CalMath::zeroLoadNaUv) */
int32_t zeroLoadNa(uint8_t r, uint32_t uv)
{
    const uint32_t mv = uv / 1000u;
    if (r == Cal::Low && s_zlJ != 0xFFFFu) {
        const int32_t fa = s_zfOn ? s_zf.f[s_zlJ] : 0, fb = s_zfOn ? s_zf.f[s_zlJ + 1u] : 0;
        const uint32_t a0 = s_d.zlV[s_zlJ];
        const uint32_t a1 = s_d.zlV[s_zlJ + 1u];
        /* only inside the band: outside it the INA has one side, so the table holds at once (no 45 uA spike while settling) */
        if (s_zlHi && mv < a1 && mv * 1000u + CFG_CAL_ZL_BAND_DOWN_UV >= a0 * 1000u) {
            return s_d.zl[Cal::Low][s_zlJ + 1u] * CFG_CAL_ZL_UNIT_NA + fb + s_zlive[Cal::Low] / 256;
        }
        if (!s_zlHi && mv > a0 && mv * 1000u < a1 * 1000u + CFG_CAL_ZL_BAND_UP_UV) {
            return s_d.zl[Cal::Low][s_zlJ] * CFG_CAL_ZL_UNIT_NA + fa + s_zlive[Cal::Low] / 256;
        }
    }
    /* K1 closed: the post side's own load, 0 now [V] zkr-1 */
    const int32_t post = Relay::k1Closed() ? (int32_t)((mv * CFG_POST_NA_PER_KV) / 1000000u) : 0;
    const uint16_t n = s_d.zlN > CFG_CAL_ZL_MAX ? 0u : s_d.zlN;
    if (r == Cal::Low) {
        return CalMath::zeroLoadNaUv(s_d.zlV, s_d.zl[r], s_zfOn ? s_zf.f : nullptr, CFG_CAL_ZL_UNIT_NA, n, s_zlJ, uv,
                                     s_zaOn ? s_za.a : nullptr, CFG_CAL_ZARC_UNIT_NA) +
               zeroLiveNa(r, mv) + post;
    }
    return CalMath::zeroLoad(s_d.zlV, s_d.zl[r], n, mv) * zlUnit(r) + zeroLiveNa(r, mv) + post;
}

PA_COLD void onZarc(Store::Rec &r)
{
    if (r.res != Store::Ok && r.res != Store::Part) {   /* none taken yet: the line alone, as before */
        s_za.n = 0u;
    }
    derive();
    s_calDone = true;
    Settings::load(nullptr);
}

PA_COLD void onZtab(Store::Rec &r)
{
    if (r.res == Store::Bad || r.res == Store::Fail) {   /* blank: none taken yet, the main table alone */
        s_zf.n = 0u;
        Fault::raise(FAULT_CAL, r.res == Store::Bad ? 13u : 14u, faultRuntimeSeverity(FAULT_CAL));
    } else if (r.res == Store::Blank) {
        s_zf.n = 0u;
    }
    Store::load(s_zarec, onZarc);
}

PA_COLD void onCtab(Store::Rec &r)
{
    if (r.res == Store::Bad || r.res == Store::Fail) {
        s_ct.n = 0u;
        Fault::raise(FAULT_CAL, r.res == Store::Bad ? 11u : 12u, faultRuntimeSeverity(FAULT_CAL));
    }
    Store::load(s_zrec, onZtab);
}

PA_COLD void onLtab(Store::Rec &r)
{
    if (r.res == Store::Bad || r.res == Store::Fail) {
        s_lt.n = 0u;
        Fault::raise(FAULT_CAL, r.res == Store::Bad ? 9u : 10u, faultRuntimeSeverity(FAULT_CAL));
    }
    Store::load(s_crec, onCtab);
}

PA_COLD void onAtab(Store::Rec &r)
{
    if (r.res == Store::Bad || r.res == Store::Fail) {
        s_at.n = 0u;
        Fault::raise(FAULT_CAL, r.res == Store::Bad ? 7u : 8u, faultRuntimeSeverity(FAULT_CAL));
    }
    Store::load(s_lrec, onLtab);
}

PA_COLD void onVtab(Store::Rec &r)
{
    if (r.res == Store::Bad || r.res == Store::Fail) {
        s_vt.n = 0u;
        Fault::raise(FAULT_CAL, r.res == Store::Bad ? 5u : 6u, faultRuntimeSeverity(FAULT_CAL));
    }
    Store::load(s_arec, onAtab);
}

PA_COLD void onCal(Store::Rec &r)
{
    if (r.res == Store::Bad || r.res == Store::Fail) {
        setDefaults();
        Fault::raise(FAULT_CAL, r.res == Store::Bad ? 1u : 2u, faultRuntimeSeverity(FAULT_CAL));
    }
    derive();
    Store::load(s_vrec, onVtab);
}

/* ---- guided calibration (cold) ------------------------------------------------------------------------------- */

constexpr uint8_t kSrcLdo = 3, kSrcAds0 = 4, kSrcAds1 = 5;

enum class Kind : uint8_t { None, Vset, Ldo, Ads, Cur, Iset, Zl };

struct Cap {
    bool     on;
    bool     wait;
    uint8_t  src;     /* 0..2 range channel IN0..IN2, 3 LDO_VOLT IN3, 4..5 ADS1115 AIN0, AIN1 */
    uint16_t n;
    uint8_t  fails;
    uint32_t sum;
    uint32_t t0;
    void   (*done)(bool ok, int32_t uv);
} s_cap;

struct Pend {
    Kind    k;
    uint8_t idx;
    uint8_t got;       /* bit per point taken */
    int32_t x[2];
    int32_t y[2];
    int32_t cur;       /* x of the point just captured or set, waiting for 'cal dmm' */
    uint8_t pt;
    bool    ready;
} s_p;

void capFinish(bool ok)
{
    s_cap.on = false;
    s_cap.done(ok, ok ? (int32_t)(s_cap.sum / s_cap.n) : 0);
}

void adcCb(bool ok, uint8_t, uint16_t code, void *)
{
    s_cap.wait = false;
    if (ok) {
        s_cap.sum += Adc51701::uvOf(code);
        s_cap.n++;
    } else {
        s_cap.fails++;
    }
}

void capTask()
{
    if (!s_cap.on || s_cap.wait) {
        return;
    }
    if (s_cap.src >= kSrcAds0) {
        if (Ads1115::streamMs() < CFG_ADS_SETTLE_MS) {
            Ads1115::meanReset(Ads1115::Mean::Cal);
        }
        const bool done = Ads1115::streamCh() == s_cap.src - kSrcAds0 && Ads1115::meanN(Ads1115::Mean::Cal) >= CFG_CAL_ADS_N;
        if (done || msSince(s_cap.t0) > CFG_CAL_ADS_TIMEOUT_MS) {
            s_cap.sum = (uint32_t)(Ads1115::meanOutUv(Ads1115::Mean::Cal) / 8);   /* at the pin */
            s_cap.n   = 1u;
            Ads1115::captureEnd();
            capFinish(done);
        }
        return;
    }
    const uint16_t need = CFG_CAL_CAP_N;
    if (s_cap.n >= need || s_cap.fails > 8u) {
        capFinish(s_cap.n >= need);
        return;
    }
    s_cap.wait = Adc51701::read(s_cap.src, adcCb, nullptr);
}

bool capStart(uint8_t src, void (*done)(bool, int32_t))
{
    if (s_cap.on) {
        return false;
    }
    memset(&s_cap, 0, sizeof(s_cap));
    s_cap.on   = true;
    s_cap.src  = src;
    s_cap.done = done;
    s_cap.t0   = millis();
    if (src >= kSrcAds0) {
        Ads1115::captureStart((uint8_t)(src - kSrcAds0));
    }
    return true;
}

/* raw current of range r from the INx pin uV: nA for low and mid, uA for high */
int32_t rawCur(uint8_t r, uint32_t uv)
{
    const bool     neg = uv < CFG_INA_REF_UV;   /* an amplifier offset under the pedestal */
    const uint32_t d   = neg ? CFG_INA_REF_UV - uv : uv - CFG_INA_REF_UV;
    const int32_t  s   = neg ? -1 : 1;
    switch (r) {
    case 0:  return s * (int32_t)Fix::mulDiv<1000000u, CFG_SHUNT_200R_NV_PER_UA, CFG_VREF_UV>(d);
    case 1:  return s * (int32_t)Fix::mulDiv<1000000u, CFG_SHUNT_2R_NV_PER_UA, CFG_VREF_UV>(d);
    default: return s * (int32_t)Fix::mulDiv<1000u, CFG_SHUNT_20MR_NV_PER_UA, CFG_VREF_UV>(d);
    }
}

const char *const kRng[3]  = {"low", "mid", "high"};
const char *const kAds[4]  = {"ads0", "ads1", "ads2", "ads3"};
const char *const kState[] = {"?", "ok", "one copy", "blank", "BAD CRC", "I/O FAIL"};

/* "12.345678" or "-0.5" -> 12345678 or -500000: six decimals, no float */
bool parseMicro(const char *s, int32_t &out)
{
    bool neg = false;
    if (*s == '-') {
        neg = true;
        s++;
    }
    uint32_t whole = 0u, frac = 0u, digits = 0u;
    bool     dot = false, any = false;
    for (; *s != '\0'; s++) {
        if (*s == '.' && !dot) { dot = true; continue; }
        if (*s < '0' || *s > '9' || whole > 2000u) return false;
        any = true;
        if (dot) {
            if (++digits > 6u) return false;
            frac = frac * 10u + (uint32_t)(*s - '0');
        } else {
            whole = whole * 10u + (uint32_t)(*s - '0');
        }
    }
    while (digits++ < 6u) frac *= 10u;
    const int32_t v = (int32_t)(whole * 1000000u + frac);
    out = neg ? -v : v;
    return any;
}

/* 'cal set' fields: kind 0 plain, 1 gain in ppm, 2 ISET measured uA */
struct Field {
    const char *name;
    uint16_t    off;
    uint8_t     kind;
};
#define LIN(n, m) {n "g", (uint16_t)offsetof(Data, m.dg), 1}, {n "o", (uint16_t)offsetof(Data, m.o), 0}
const Field kFields[] = {
    LIN("v", vset), LIN("l", ldo), LIN("a0", ads[0]), LIN("a1", ads[1]), LIN("a2", ads[2]), LIN("a3", ads[3]),
    LIN("lo", cur[0]), LIN("mi", cur[1]), LIN("hi", cur[2]),
    {"i1", (uint16_t)offsetof(Data, iset[0]), 2}, {"i2", (uint16_t)offsetof(Data, iset[1]), 2},
    {"i3", (uint16_t)offsetof(Data, iset[2]), 2}, {"i4", (uint16_t)offsetof(Data, iset[3]), 2},
    {"i5", (uint16_t)offsetof(Data, iset[4]), 2}, {"date", (uint16_t)offsetof(Data, date), 0},
};

int32_t ppmOf(int32_t dg) { return Fix::mulDivS<15625u, 262144u, (1u << 27)>(dg); }

/* ---- auto-zero, once at start, output off. LOW: the mean of the stream, the one MEAS gives, must be 0. MID and HIGH: their
 * no-load reading holds the offset the load calibration put there, so only what moved since kAzRef was taken goes. */
enum class Az : uint8_t { Off, LowStart, Low, Mid, High };
constexpr uint16_t kAzRef = CFG_CAL_ZL_MAX - 1u;   /* zl[mid], zl[high] here: no-load reading at calibration, 0 = not taken */
Az          s_azSt = Az::Off;
uint32_t    s_azT0, s_azMs, s_azFirstMs;
int32_t     s_azLast, s_azSum;
uint8_t     s_azN;
bool        s_azSay, s_azSetRef, s_azFirst;   /* first: one quick pass of all three ranges, then LOW is followed */
const char *s_azWhy = "not run";
bool        s_azIdle, s_azHave;       /* idle: the zero followed while the output is off */
uint32_t    s_azQuietMs, s_azEndMs, s_azSteps;
int64_t     s_azAcc, s_azUv;          /* LOW and OUT+, every sample of CFG_CAL_AZ_APER_US */
bool        s_azCalm = true;          /* the capacitor gives nothing back (CapModel) */
int32_t     s_azRestUv;               /* OUT+ at the last zero */
uint32_t    s_azMoveMs;               /* when it last moved */

PA_COLD void azShow()
{
    if (s_azWhy) {
        Debug::printf("  auto-zero: %s\r\n", s_azWhy);
    } else {
        Debug::printf("  auto-zero: low %ld nA  mid %ld nA%s  high %ld uA%s, all ranges %lu ms, settled %lu ms after start\r\n", (long)s_az[0], (long)s_az[1],
                      s_d.zl[1][kAzRef] ? "" : " (no reference)", (long)s_az[2], s_d.zl[2][kAzRef] ? "" : " (no reference)",
                      (unsigned long)s_azFirstMs, (unsigned long)s_azMs);
    }
}

PA_COLD void azEnd(const char *why)
{
    s_azSt     = Az::Off;
    s_azEndMs  = millis();
    Acq::auxInCurrentSlot(false);
    if (s_azIdle) {
        s_azIdle = false;   /* stopped half way: the last one stays in use */
        return;
    }
    s_azWhy    = why;
    s_azMs     = s_azEndMs;
    s_azSetRef = false;
    if (s_azSay) {
        azShow();
    }
}

bool azQuiet() { return !SourceEnable::cosOn() && !SourceEnable::lmrOn() && !Relay::k1Closed(); }

PA_COLD bool azTooFar(uint8_t r, int32_t v)
{
    static constexpr int32_t kMax[3] = {CFG_CAL_AZ_LOW_NA, CFG_CAL_AZ_MID_NA, CFG_CAL_AZ_HIGH_UA};
    if (v <= kMax[r] && v >= -kMax[r]) {
        return false;
    }
    const bool idle = s_azIdle;
    azEnd("zero too far off");
    if (!idle) {
        Fault::raise(FAULT_CAL, 9u, faultRuntimeSeverity(FAULT_CAL));
    }
    return true;
}

PA_COLD void onAz(bool ok, int32_t uv)
{
    const uint8_t r = s_azSt == Az::Mid ? 1u : 2u;
    if (!ok || !azQuiet()) {
        azEnd(ok ? "output came on" : "no reading");
        return;
    }
    s_azSum += lin(s_d.cur[r], rawCur(r, (uint32_t)uv));
    if (++s_azN < CFG_CAL_AZ_ROUNDS) {
        if (!capStart(r, onAz)) azEnd("ADC busy");
        return;
    }
    const int32_t v = s_azSum / (int32_t)CFG_CAL_AZ_ROUNDS, unit = r == 1u ? zlUnit(1u) : 1;   /* high: uA, close to its 1.024 uA unit */
    if (s_azSetRef) {
        s_d.zl[r][kAzRef] = (int16_t)(v / unit);
        s_az[r]           = 0;
    } else if (s_d.zl[r][kAzRef] != 0) {
        const int32_t d = v - s_d.zl[r][kAzRef] * unit;
        if (azTooFar(r, d)) {
            return;
        }
        s_az[r] = d;
    }
    if (r == 2u) {
        if (!s_azFirst) {
            azEnd(nullptr);
            return;
        }
        s_azFirst = false;
        s_azFirstMs = millis();
        s_azN     = 0u;
        s_azSt    = Az::LowStart;
        return;
    }
    s_azSt  = Az::High;
    s_azSum = 0;
    s_azN   = 0u;
    if (!capStart(2u, onAz)) azEnd("ADC busy");
}

/* LOW: every 50 ms mean is the new zero until two CFG_CAL_AZ_APART apart agree. */
PA_COLD void azLow()
{
    if (!azQuiet()) {
        azEnd("output came on");
        return;
    }
    if (s_azSt == Az::LowStart) {
        if (Acq::running()) {
            s_azAcc   = 0;
            s_azUv    = 0;
            s_azSteps = 0u;
            s_azHave  = false;
            s_azSt    = Az::Low;
        } else if (msSince(s_azT0) > CFG_CAL_AZ_TIMEOUT_MS) {
            azEnd("ADC busy");
        } else if (!Acq::owns()) {
            (void)Acq::start();
        }
        return;
    }
    if (!s_azHave) {
        if (msSince(s_azT0) > CFG_CAL_AZ_TIMEOUT_MS) {
            azEnd("no reading");
        }
        return;
    }
    const int32_t rest = (int32_t)(s_azUv / (int64_t)s_azSteps), moved = rest - s_azRestUv;
    if (moved > CFG_CAL_AZ_IDLE_MOVE_UV || moved < -CFG_CAL_AZ_IDLE_MOVE_UV) {
        s_azRestUv = rest;
        s_azMoveMs = millis();
    }
    if (!s_azFirst && msSince(s_azMoveMs) < CFG_CAL_AZ_IDLE_MOVE_MS) {
        s_azSt = Az::LowStart;   /* the first pass takes it as it is: every range within 1.5 s */
        if (msSince(s_azT0) > CFG_CAL_AZ_TIMEOUT_MS) {
            azEnd("not settled");
        }
        return;
    }
    /* The rest voltage sets the idle current: the OUT+ divider through the shunt, 1.82 nA per mV under the reference and
     * 2.23 above [V] 26.192, 26.194. The table is taken at the reference voltage, so a change to its first points no
     * longer changes this correction (26.199). */
    const int32_t off = rest - CFG_CAL_AZ_IDLE_UV;
    const int32_t tab = zeroLoadNa(0u, (uint32_t)(rest > 0 ? rest : 0)) - zeroLoadNa(0u, (uint32_t)CFG_CAL_AZ_IDLE_UV);
    const int32_t v   = s_az[0] + (int32_t)(s_azAcc / (int32_t)s_azSteps) + tab -
                        (int32_t)(((int64_t)off * (off > 0 ? CFG_CAL_AZ_IDLE_NA_V : CFG_CAL_AZ_IDLE_NA_V_LOW)) / 1000000);
    if (azTooFar(0u, v)) {
        return;
    }
    s_az[0] = v;   /* at once: the reading is 0 while the rest of the settling is followed */
    if (s_azN == 0u) {
        s_azLast = v;
    }
    if (!s_azFirst && s_azN++ < CFG_CAL_AZ_APART) {
        s_azSt = Az::LowStart;
        return;
    }
    const int32_t d = v - s_azLast;
    if (!s_azFirst && (d > CFG_CAL_AZ_SETTLED_NA || d < -CFG_CAL_AZ_SETTLED_NA)) {
        s_azN  = 0u;
        s_azSt = Az::LowStart;
        if (msSince(s_azT0) > CFG_CAL_AZ_TIMEOUT_MS) {
            azEnd("not settled");
        }
        return;
    }
    s_azSt  = Az::Mid;
    Acq::auxInCurrentSlot(true);
    s_azSum = 0;
    s_azN   = 0u;
    if (!capStart(1u, onAz)) azEnd("ADC busy");
}

PA_COLD void printLin(const char *n, const Lin &l)
{
    Debug::printf("  %-4s %+ld ppm  %+ld\r\n", n, (long)ppmOf(l.dg), (long)l.o);
}

PA_COLD void show()
{
    Debug::printf("  cal %s #%lu date %lu\r\n", kState[s_rec.res],
                  (unsigned long)s_rec.seq, (unsigned long)s_d.date);
    printLin("vset", s_d.vset);
    printLin("ldo", s_d.ldo);
    for (uint8_t i = 0; i < 4u; i++) printLin(kAds[i], s_d.ads[i]);
    for (uint8_t i = 0; i < 3u; i++) printLin(kRng[i], s_d.cur[i]);
    Debug::print("  iset uA");
    for (uint8_t i = 0; i < 5u; i++) Debug::printf(" %ld", (long)(s_d.iset[i] + (int32_t)kIsetUa[i]));
    Debug::printf("\r\n  vt %s #%lu  at %s #%lu  lt %s #%lu  cap %s #%lu  zf %s #%lu\r\n", s_vtOn ? "on" : "off", (unsigned long)s_vrec.seq, s_atOn ? "on" : "off",
                  (unsigned long)s_arec.seq, s_ltOn ? "on" : "off", (unsigned long)s_lrec.seq, s_ctOn ? "on" : "off",
                  (unsigned long)s_crec.seq, s_zfOn ? "on" : "off", (unsigned long)s_zrec.seq);
    azShow();
}

PA_COLD void showZl()
{
    Debug::printf("  zero-load nA at OUT+: V low mid high fine | live low %ld mid %ld high %ld (learned %lu)\r\n", (long)(s_zlive[0] / 256),
                  (long)(s_zlive[1] / 256), (long)(s_zlive[2] / 256), (unsigned long)s_zliveN);
    for (uint16_t k = 0; k < s_d.zlN; k++) {
        Debug::printf("  %2u %2u.%03u %6ld %6ld %6ld %5d\r\n", (unsigned)k, (unsigned)(s_d.zlV[k] / 1000u),
                      (unsigned)(s_d.zlV[k] % 1000u), (long)s_d.zl[0][k] * zlUnit(0u),
                      (long)s_d.zl[1][k] * zlUnit(1u), (long)s_d.zl[2][k] * zlUnit(2u), k < CFG_CAL_ZF_N ? (int)s_zf.f[k] : 0);
    }
    Debug::printf("  jump seg %u hi %u ref %ld d %ld flips %u ok %u quiet %u uv %lu seen %lu low %lu settled %lu\r\n", (unsigned)s_zlJ,
                  (unsigned)s_zlHi, (long)s_zlRef, (long)s_zlD, (unsigned)s_zlFlips, (unsigned)s_zlRefOk, (unsigned)s_zlQuiet, (unsigned long)s_zlUv,
                  (unsigned long)s_zlSeen[0], (unsigned long)s_zlSeen[1], (unsigned long)s_zlSeen[2]);
}

PA_COLD void onSaveArc(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  za saved #%lu\r\n", (unsigned long)r.seq);
    } else {
        Debug::print("  save FAILED\r\n");
        Fault::raise(FAULT_CAL, 4u, faultRuntimeSeverity(FAULT_CAL));
    }
}

PA_COLD void onSaveZ(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  zf saved #%lu\r\n", (unsigned long)r.seq);
        Store::save(s_zarec, onSaveArc);
    } else {
        Debug::print("  save FAILED\r\n");
        Fault::raise(FAULT_CAL, 4u, faultRuntimeSeverity(FAULT_CAL));
    }
}

PA_COLD void onSaveC(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  cap saved #%lu\r\n", (unsigned long)r.seq);
        Store::save(s_zrec, onSaveZ);
    } else {
        Debug::print("  save FAILED\r\n");
        Fault::raise(FAULT_CAL, 4u, faultRuntimeSeverity(FAULT_CAL));
    }
}

PA_COLD void onSaveL(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  lt saved #%lu\r\n", (unsigned long)r.seq);
        Store::save(s_crec, onSaveC);
    } else {
        Debug::print("  save FAILED\r\n");
        Fault::raise(FAULT_CAL, 4u, faultRuntimeSeverity(FAULT_CAL));
    }
}

PA_COLD void onSaveA(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  at saved #%lu\r\n", (unsigned long)r.seq);
        Store::save(s_lrec, onSaveL);
    } else {
        Debug::print("  save FAILED\r\n");
        Fault::raise(FAULT_CAL, 4u, faultRuntimeSeverity(FAULT_CAL));
    }
}

PA_COLD void onSaveV(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  vt saved #%lu\r\n", (unsigned long)r.seq);
        Store::save(s_arec, onSaveA);
    } else {
        Debug::print("  save FAILED\r\n");
        Fault::raise(FAULT_CAL, 4u, faultRuntimeSeverity(FAULT_CAL));
    }
}

PA_COLD void onReloadArc(Store::Rec &r)
{
    if (r.res != Store::Ok && r.res != Store::Part) {
        s_za.n = 0u;
    }
    derive();
    Debug::printf("  za %s #%lu\r\n", s_zaOn ? "on" : "off", (unsigned long)r.seq);
}

PA_COLD void onReloadZ(Store::Rec &r)
{
    if (r.res != Store::Ok && r.res != Store::Part) {
        s_zf.n = 0u;
    }
    derive();
    Debug::printf("  zf %s #%lu\r\n", s_zfOn ? "on" : "off", (unsigned long)r.seq);
    Store::load(s_zarec, onReloadArc);
}

PA_COLD void onReloadC(Store::Rec &r)
{
    if (r.res != Store::Ok && r.res != Store::Part) {
        s_ct.n = 0u;
    }
    derive();
    Debug::printf("  cap %s #%lu\r\n", s_ctOn ? "on" : "off", (unsigned long)r.seq);
    Store::load(s_zrec, onReloadZ);
}

PA_COLD void onReloadL(Store::Rec &r)
{
    if (r.res != Store::Ok && r.res != Store::Part) {
        s_lt.n = 0u;
    }
    derive();
    Debug::printf("  lt %s #%lu\r\n", s_ltOn ? "on" : "off", (unsigned long)r.seq);
    Store::load(s_crec, onReloadC);
}

PA_COLD void onReloadA(Store::Rec &r)
{
    if (r.res != Store::Ok && r.res != Store::Part) {
        s_at.n = 0u;
    }
    derive();
    Debug::printf("  at %s #%lu\r\n", s_atOn ? "on" : "off", (unsigned long)r.seq);
    Store::load(s_lrec, onReloadL);
}

PA_COLD void onReloadV(Store::Rec &r)
{
    if (r.res != Store::Ok && r.res != Store::Part) {
        s_vt.n = 0u;
    }
    derive();
    Debug::printf("  vt %s #%lu\r\n", s_vtOn ? "on" : "off", (unsigned long)r.seq);
    Store::load(s_arec, onReloadA);
}

PA_COLD void onSave(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  saved #%lu\r\n", (unsigned long)r.seq);
        Store::save(s_vrec, onSaveV);
    } else {
        Debug::print("  save FAILED\r\n");
        Fault::raise(FAULT_CAL, 4u, faultRuntimeSeverity(FAULT_CAL));
    }
}

PA_COLD void onReload(Store::Rec &r)
{
    if (r.res == Store::Bad || r.res == Store::Fail) {
        setDefaults();
    }
    derive();
    Debug::printf("  cal %s #%lu\r\n", r.res == Store::Ok || r.res == Store::Part ? "loaded" : "defaults", (unsigned long)r.seq);
    Store::load(s_vrec, onReloadV);
}

/* ---- the points ---- */
Lin *targetLin()
{
    switch (s_p.k) {
    case Kind::Vset: return &s_d.vset;
    case Kind::Ldo:  return &s_d.ldo;
    case Kind::Ads:  return &s_d.ads[s_p.idx];
    default:         return &s_d.cur[s_p.idx];
    }
}

PA_COLD void armPoint(int32_t x)
{
    s_p.cur   = x;
    s_p.ready = true;
}

PA_COLD void onRaw(bool ok, int32_t uv)
{
    if (!ok) {
        Debug::print("  no reading\r\n");
        s_p.k = Kind::None;
        return;
    }
    char b[16];
    if (s_p.k == Kind::Cur) {
        const int32_t v = rawCur(s_p.idx, (uint32_t)uv);
        armPoint(v);
        Debug::printf("  raw %ld %s, now: cal dmm <mA>\r\n", (long)v, s_p.idx == 2u ? "uA" : "nA");
    } else {
        armPoint(uv);
        Debug::printf("  raw %s V, now: cal dmm <V>\r\n", Debug::fixed(b, sizeof(b), uv, 6));
    }
}

PA_COLD void onZl(bool ok, int32_t uv)
{
    const uint8_t r = s_p.idx;
    const uint16_t k = (uint16_t)s_p.cur;
    s_p.k = Kind::None;
    if (!ok) {
        Debug::print("  no reading\r\n");
        return;
    }
    uint32_t mv;
    if (!Ovp::outMv(mv, 500u)) {
        Debug::print("  no OUT+ reading\r\n");
        return;
    }
    const uint32_t want = s_d.zlV[k];
    if ((mv > want ? mv - want : want - mv) > CFG_CAL_ZL_TOL_MV) {
        Debug::printf("  OUT+ %lu mV, point is %lu mV: vout first\r\n", (unsigned long)mv, (unsigned long)want);
        return;
    }
    int32_t na = lin(s_d.cur[r], rawCur(r, (uint32_t)uv));
    if (r == 2u) {
        na *= 1000;   /* high range is in uA */
    }
    int32_t u = (na + (na < 0 ? -zlUnit(r) / 2 : zlUnit(r) / 2)) / zlUnit(r);
    if (u > INT16_MAX || u < INT16_MIN) {
        Debug::printf("  zl %s [%u] failed: %ld nA does not fit the table\r\n", kRng[r], (unsigned)k, (long)na);
        return;
    }
    s_d.zl[r][k] = (int16_t)u;
    s_az[r]      = 0;   /* the curve is new */
    if (r == 0u && k < CFG_CAL_ZF_N) {
        s_zf.f[k] = 0;   /* measured against the old point */
    }
    Debug::printf("  zl %s [%u] %ld nA at %lu mV\r\n", kRng[r], (unsigned)k, (long)(u * zlUnit(r)), (unsigned long)mv);
}

PA_COLD void cmdDmm(uint8_t argc, char **argv)
{
    int32_t v;
    if (!s_p.ready || argc < 3 || !parseMicro(argv[2], v)) {
        Debug::print("  cal step first\r\n");
        return;
    }
    s_p.ready = false;
    if (s_p.k == Kind::Iset) {
        s_d.iset[s_p.idx] = v / 1000 - (int32_t)kIsetUa[s_p.idx];   /* DMM mA with 6 decimals = nA, kept in uA */
        derive();
        Debug::printf("  iset %u: %ld uA\r\n", (unsigned)s_p.idx + 1u, (long)(v / 1000));
        return;
    }
    int32_t y = v;   /* DMM volts in uV; for currents the DMM mA as uA */
    int32_t x = s_p.cur;
    if (s_p.k == Kind::Ldo) {
        y = (int32_t)Fix::mulDiv<CFG_DIV_LDO_VOLT_PPM, 1000000u, 20000000u>((uint32_t)v);
    } else if (s_p.k == Kind::Ads) {
        y = (int32_t)Fix::mulDiv<CFG_DIV_OUT_PPM, 1000000u, 20000000u>((uint32_t)v);
    } else if (s_p.k == Kind::Cur) {
        y = s_p.idx == 2u ? v / 1000 : v;   /* mA with 6 decimals = nA; high range wants uA */
    } else if (s_p.k == Kind::Vset) {
        x = v;       /* the fit is measured -> asked */
        y = s_p.cur;
    }
    const uint8_t b = s_p.pt;
    s_p.x[b] = x;
    s_p.y[b] = y;
    s_p.got |= (uint8_t)(1u << b);
    if (s_p.got != 3u) {
        Debug::print("  point stored, do the other\r\n");
        return;
    }
    Lin l;
    if (!CalMath::fit(s_p.x[0], s_p.y[0], s_p.x[1], s_p.y[1], l)) {
        Debug::print("  points too close or gain out of range\r\n");
        s_p.got = 0u;
        return;
    }
    *targetLin() = l;
    derive();
    printLin("fit", l);
    s_p.got = 0u;
}

PA_COLD void cmdStep(uint8_t argc, char **argv)
{
    if (argc < 3 || s_cap.on) {
        Debug::print("  step: vset|ldo|ads0|ads1|low|mid|high <1|2>, iset <1..5>, zl <rng> <k>\r\n");
        return;
    }
    const char    *w = argv[2];
    const unsigned n = argc >= 4 ? (unsigned)strtoul(argv[3], nullptr, 0) : 0u;
    Kind           k = Kind::None;
    uint8_t        idx = 0u, src = 0u;
    if (strcmp(w, "zl") == 0 && argc >= 5) {
        for (uint8_t r = 0; r < 3u; r++) {
            if (strcmp(argv[3], kRng[r]) == 0) {
                idx = r;
            }
        }
        const unsigned kk = (unsigned)strtoul(argv[4], nullptr, 0);
        if (kk >= s_d.zlN || !capStart(idx, onZl)) {
            Debug::print("  bad point\r\n");
            return;
        }
        s_p.k   = Kind::Zl;
        s_p.idx = idx;
        s_p.cur = (int32_t)kk;
        s_p.ready = false;
        return;
    }
    if (strcmp(w, "iset") == 0 && n >= 1u && n <= 5u) {
        k   = Kind::Iset;
        idx = (uint8_t)(n - 1u);
        Setpoints::isetSetUa(kIsetUa[idx], false);
        s_p.k = k; s_p.idx = idx; s_p.ready = true;
        Debug::printf("  ISET %lu uA asked, now: cal dmm <mA>\r\n", (unsigned long)kIsetUa[idx]);
        return;
    }
    if (n != 1u && n != 2u) {
        Debug::print("  point 1 or 2\r\n");
        return;
    }
    if (strcmp(w, "vset") == 0) {
        k = Kind::Vset;
    } else if (strcmp(w, "ldo") == 0) {
        k = Kind::Ldo; src = kSrcLdo;
    } else if (strcmp(w, "ads0") == 0 || strcmp(w, "ads1") == 0) {
        k = Kind::Ads; idx = (uint8_t)(w[3] - '0'); src = (uint8_t)(kSrcAds0 + idx);
    } else {
        for (uint8_t r = 0; r < 3u; r++) {
            if (strcmp(w, kRng[r]) == 0) {
                k = Kind::Cur; idx = r; src = r;
            }
        }
    }
    if (k == Kind::None) {
        Debug::print("  ?\r\n");
        return;
    }
    if (s_p.k != k || s_p.idx != idx) {
        s_p.got = 0u;   /* a new fit starts */
    }
    s_p.k  = k;
    s_p.idx = idx;
    s_p.pt = (uint8_t)(n - 1u);
    s_p.ready = false;
    if (k == Kind::Vset) {
        const uint32_t asked = n == 1u ? 1000000u : 14000000u;   /* 1 V and 14 V through the plain law */
        Setpoints::vsetRaw(Setpoints::codeForMv(asked / 1000u, false));
        armPoint((int32_t)asked);
        Debug::printf("  VSET for %lu V asked, now: cal dmm <V>\r\n", (unsigned long)(asked / 1000000u));
    } else if (!capStart(src, onRaw)) {
        Debug::print("  busy\r\n");
    }
}

PA_COLD void cmdSet(uint8_t argc, char **argv)
{
    int32_t v;
    if (argc < 4) {
        Debug::print("  set <field> <value>\r\n");
        return;
    }
    for (uint8_t i = 0; i < sizeof(kFields) / sizeof(kFields[0]); i++) {
        if (strcmp(argv[2], kFields[i].name) == 0) {
            char *end = nullptr;
            v = (int32_t)strtol(argv[3], &end, 0);
            if (*end != '\0') {
                break;
            }
            if (kFields[i].kind == 2u) {
                v -= (int32_t)kIsetUa[(kFields[i].off - offsetof(Data, iset)) / 4u];
            } else if (kFields[i].kind == 1u) {
                if (v < -500000 || v > 500000) {
                    Debug::print("  +-500000 ppm\r\n");
                    return;
                }
                v = Fix::mulDivS<262144u, 15625u, 500000u>(v);
            }
            memcpy((uint8_t *)&s_d + kFields[i].off, &v, 4);
            derive();
            show();
            return;
        }
    }
    Debug::print("  ?\r\n");
}

/* cal vt|at|lt <k> <uV> | on | off; cal cap <k> <nF>, the last one the capacitor in 10 nF; cal at on <ppm> <pin uV> */
PA_COLD void cmdTab(uint8_t argc, char **argv, Lin &of, const Lin &line, uint16_t &n, int16_t *uv, uint16_t size, const bool &live)
{
    const char *a = argc >= 3 ? argv[2] : "";
    if (strcmp(a, "on") == 0 || strcmp(a, "off") == 0) {
        of = argc >= 5 ? Lin{Fix::mulDivS<262144u, 15625u, 100000u>(strtol(argv[3], nullptr, 10)), (int32_t)strtol(argv[4], nullptr, 10)} : line;
        n  = a[1] == 'n' ? size : 0u;
        derive();
    } else if (argc >= 4) {
        char               *e1 = nullptr, *e2 = nullptr;
        const unsigned long k = strtoul(a, &e1, 10);
        const long          v = strtol(argv[3], &e2, 10);
        if (*e1 != '\0' || *e2 != '\0' || k >= size || v < -32767 || v > 32767) {
            Debug::printf("  %s <0..%u> <value>\r\n", argv[1], (unsigned)size - 1u);
            return;
        }
        uv[k] = (int16_t)v;
        Debug::printf("  %s %lu = %ld\r\n", argv[1], k, v);
        return;
    }
    Debug::printf("  %s %s crc %08lX\r\n", argv[1], live ? "on" : "off",
                  (unsigned long)Store::crc32((const uint8_t *)uv, size * sizeof(uv[0])));
}

/* 'cal zf <k> <nA>': add nA to LOW fine point k. 'cal zf clear'. Then 'cal save' */
PA_COLD void cmdZf(uint8_t argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[2], "clear") == 0) {
        memset(&s_zf, 0, sizeof(s_zf));
        memset(s_zlive, 0, sizeof(s_zlive));
        derive();
        Debug::print("  zf cleared, not saved\r\n");
        return;
    }
    if (argc < 4 || s_d.zlN > CFG_CAL_ZF_N) {
        Debug::print("  zf <k> <nA> | clear\r\n");
        return;
    }
    char          *e1 = nullptr, *e2 = nullptr;
    const unsigned k  = (unsigned)strtoul(argv[2], &e1, 0);
    const long     d  = strtol(argv[3], &e2, 0);
    const long     v  = (k < s_d.zlN ? (long)s_zf.f[k] : 0L) + d;
    if (*e1 != '\0' || *e2 != '\0' || k >= s_d.zlN || v > INT16_MAX || v < INT16_MIN) {
        Debug::print("  bad point or value\r\n");
        return;
    }
    s_zf.f[k] = (int16_t)v;
    s_zf.n    = s_d.zlN;
    derive();
    Debug::printf("  zf [%u] %ld nA at %lu mV\r\n", k, v, (unsigned long)s_d.zlV[k]);
}

/* 'cal za <k> <sag nA> <skew nA>': the arch of the segment from point k up. 'cal za': the ones set. 'cal za clear'. */
PA_COLD void cmdZa(uint8_t argc, char **argv)
{
    if (argc == 3 && strcmp(argv[2], "clear") == 0) {
        memset(&s_za, 0, sizeof(s_za));
        derive();
        Debug::print("  za cleared, not saved\r\n");
        return;
    }
    if (argc < 5) {
        for (uint16_t k = 0u; s_zaOn && k + 1u < s_d.zlN; k++) {
            if (s_za.a[2u * k] != 0 || s_za.a[2u * k + 1u] != 0) {
                Debug::printf("  za [%u] %u mV: sag %d, skew %d nA\r\n", (unsigned)k, (unsigned)s_d.zlV[k],
                              s_za.a[2u * k] * CFG_CAL_ZARC_UNIT_NA, s_za.a[2u * k + 1u] * CFG_CAL_ZARC_UNIT_NA);
            }
        }
        Debug::printf("  za %s. za <k> <sag nA> <skew nA> | clear\r\n", s_zaOn ? "on" : "off");
        return;
    }
    char          *e1 = nullptr, *e2 = nullptr, *e3 = nullptr;
    const unsigned k  = (unsigned)strtoul(argv[2], &e1, 0);
    const long     g  = strtol(argv[3], &e2, 0) / CFG_CAL_ZARC_UNIT_NA, w = strtol(argv[4], &e3, 0) / CFG_CAL_ZARC_UNIT_NA;
    if (*e1 != '\0' || *e2 != '\0' || *e3 != '\0' || !s_zfOn || k + 1u >= s_d.zlN || g > 127 || g < -127 || w > 127 || w < -127) {
        Debug::print("  bad segment or value\r\n");
        return;
    }
    s_za.a[2u * k]      = (int8_t)g;
    s_za.a[2u * k + 1u] = (int8_t)w;
    s_za.n              = s_d.zlN;
    derive();
    Debug::printf("  za [%u] %u mV: sag %ld, skew %ld nA\r\n", k, (unsigned)s_d.zlV[k], g * CFG_CAL_ZARC_UNIT_NA, w * CFG_CAL_ZARC_UNIT_NA);
}

/* One more zero-load point at its interpolated value: nothing reads differently until it is corrected with 'cal zf'.
 * The own draw is curved between the points at 4.8, 5.0 and 5.5 V: +208 nA at 5.2 V, 0 on the points [V] 26.249, zgap-2 */
PA_COLD void cmdZlIns(uint8_t argc, char **argv)
{
    char          *e = nullptr;
    const unsigned mv = argc >= 3 ? (unsigned)strtoul(argv[2], &e, 0) : 0u;
    const uint16_t n  = s_d.zlN;
    uint16_t       k  = 1u;
    while (k < n && s_d.zlV[k] < mv) k++;
    if (argc < 3 || *e != '\0' || n >= CFG_CAL_ZL_MAX || n >= CFG_CAL_ZF_N || s_zf.n != n || k >= n || s_d.zlV[k] == mv ||
        s_d.zlV[k - 1u] >= mv) {
        Debug::print("  zlins <mV>: between two points, table and fine table loaded, room left\r\n");
        return;
    }
    const int32_t span = (int32_t)s_d.zlV[k] - (int32_t)s_d.zlV[k - 1u], at = (int32_t)mv - (int32_t)s_d.zlV[k - 1u];
    int32_t       v[3], fine = 0;
    for (uint8_t r = 0u; r < 3u; r++) {
        const int32_t u = r == 0u ? CFG_CAL_ZL_UNIT_NA : 1;   /* LOW in nA with its fine part, the others in table units */
        const int32_t a = (int32_t)s_d.zl[r][k - 1u] * u + (r == 0u ? s_zf.f[k - 1u] : 0);
        const int32_t b = (int32_t)s_d.zl[r][k] * u + (r == 0u ? s_zf.f[k] : 0);
        const int32_t t = a + (int32_t)(((int64_t)(b - a) * at) / span);
        if (r == 0u) {
            v[0] = t >= 0 ? (t + CFG_CAL_ZL_UNIT_NA / 2) / CFG_CAL_ZL_UNIT_NA : -((-t + CFG_CAL_ZL_UNIT_NA / 2) / CFG_CAL_ZL_UNIT_NA);
            fine = t - v[0] * CFG_CAL_ZL_UNIT_NA;
        } else {
            v[r] = t;
        }
    }
    for (uint16_t i = n; i > k; i--) {
        s_d.zlV[i] = s_d.zlV[i - 1u];
        s_zf.f[i]  = s_zf.f[i - 1u];
        for (uint8_t r = 0u; r < 3u; r++) s_d.zl[r][i] = s_d.zl[r][i - 1u];
    }
    s_d.zlV[k] = (uint16_t)mv;
    s_zf.f[k]  = (int16_t)fine;
    for (uint8_t r = 0u; r < 3u; r++) s_d.zl[r][k] = (int16_t)v[r];
    s_d.zlN = (uint16_t)(n + 1u);
    s_zf.n  = s_d.zlN;
    memset(&s_za, 0, sizeof(s_za));   /* the segments moved: the arches are measured again */
    derive();
    Debug::printf("  point %u at %u mV: low %ld nA, fine %ld, %u points, not saved\r\n", (unsigned)k, mv,
                  (long)v[0] * CFG_CAL_ZL_UNIT_NA, (long)fine, (unsigned)s_d.zlN);
}

PA_COLD void cmdCal(uint8_t argc, char **argv)
{
    const char *a = argc >= 2 ? argv[1] : "show";
    if (a[0] == '0' || a[0] == '1') {
        SelfTest::cmds[0].fn(argc, argv);   /* the old photo-MOS 'cal 0|1' */
        return;
    }
    if (strcmp(a, "show") == 0) {
        show();
        if (argc >= 3) showZl();
    } else if (strcmp(a, "save") == 0) {
        if (!Store::save(s_rec, onSave)) Debug::print("  busy\r\n");
    } else if (strcmp(a, "load") == 0) {
        if (!Store::load(s_rec, onReload)) Debug::print("  busy\r\n");
    } else if (strcmp(a, "default") == 0) {
        setDefaults();
        Debug::print("  defaults, not saved\r\n");
    } else if (strcmp(a, "pts") == 0) {
        zlPoints();
        memset(&s_zf, 0, sizeof(s_zf));
        memset(s_zlive, 0, sizeof(s_zlive));
        derive();
        Debug::printf("  %u zero-load points, all 0, not saved\r\n", (unsigned)s_d.zlN);
    } else if (strcmp(a, "zero") == 0) {   /* 'cal zero ref' then 'cal save': last step of a calibration */
        Cal::autoZero();
        s_azSay    = true;
        s_azSetRef = argc > 2 && strcmp(argv[2], "ref") == 0;
        if (s_azSt == Az::Off) azShow();
    } else if (strcmp(a, "set") == 0) {
        cmdSet(argc, argv);
    } else if (strcmp(a, "vt") == 0) {
        cmdTab(argc, argv, s_vt.of, s_d.vset, s_vt.n, s_vt.uv, CFG_VTAB_N, s_vtOn);
    } else if (strcmp(a, "at") == 0) {
        cmdTab(argc, argv, s_at.of, s_at.of, s_at.n, s_at.uv, CFG_ATAB_N, s_atOn);
    } else if (strcmp(a, "lt") == 0) {
        cmdTab(argc, argv, s_lt.of, s_d.ldo, s_lt.n, s_lt.uv, CFG_ATAB_N, s_ltOn);
    } else if (strcmp(a, "cap") == 0) {
        cmdTab(argc, argv, s_ct.of, s_ct.of, s_ct.n, s_ct.nf, CapLogic::kNf, s_ctOn);
    } else if (strcmp(a, "uz") == 0) {   /* manual zero: what is shown now becomes 0, not saved */
        if (argc > 2) {   /* bench check: this many nA more taken off in LOW */
            zeroAdd(Cal::Low, (int32_t)strtol(argv[2], nullptr, 10));
        } else {
            CapModel::userZero();
        }
        Debug::printf("  zero\r\n");
    } else if (strcmp(a, "dead") == 0) {   /* 1: show the relay-open reading, not saved */
        if (argc > 2) CapModel::g_showDead = (uint8_t)strtol(argv[2], nullptr, 10);
        Debug::printf("  dead show %u\r\n", (unsigned)CapModel::g_showDead);
    } else if (strcmp(a, "learn") == 0) {   /* 0: the live zero stops learning, not saved */
        if (argc > 2) CapModel::g_learn = (uint8_t)strtol(argv[2], nullptr, 10);
        Debug::printf("  learn %u\r\n", (unsigned)CapModel::g_learn);
    } else if (strcmp(a, "terms") == 0) {   /* the capacitor model terms of the shown current */
        CapModel::show();
    } else if (strcmp(a, "empty") == 0) {   /* near 0 V the soak branches run this many times faster, not saved */
        if (argc > 2) CapLogic::g_emptyX = (uint16_t)strtol(argv[2], nullptr, 10);
        if (argc > 3) CapLogic::g_emptyS = (uint16_t)strtol(argv[3], nullptr, 10);
        Debug::printf("  empty %u %u\r\n", (unsigned)CapLogic::g_emptyX, (unsigned)CapLogic::g_emptyS);
    } else if (strcmp(a, "lowb") == 0) {   /* share of the low soak part per branch, 1/256, not saved */
        if (argc > 3) {
            const long k = strtol(argv[2], nullptr, 10);
            if (k >= 0 && k < (long)CapLogic::kN) CapLogic::g_lowQ8[k] = (int16_t)strtol(argv[3], nullptr, 10);
        }
        for (uint8_t k = 0u; k < CapLogic::kN; k++) Debug::printf("  lowb %u %d\r\n", (unsigned)k, (int)CapLogic::g_lowQ8[k]);
    } else if (strcmp(a, "low") == 0) {   /* uV the soak curve rises more over the first 2.1 V, not saved */
        if (argc > 2) {
            const int32_t v = (int32_t)strtol(argv[2], nullptr, 10);
            CapLogic::g_lowUv = v < 0 ? 0 : (v > 1000000 ? 1000000 : v);
        }
        Debug::printf("  low %ld uV\r\n", (long)CapLogic::g_lowUv);
    } else if (strcmp(a, "still") == 0) {   /* nF of the standing-still capacitor term, not saved */
        if (argc > 2) CapLogic::g_stillNf = (int32_t)strtol(argv[2], nullptr, 10);
        Debug::printf("  still %ld nF\r\n", (long)CapLogic::g_stillNf);
    } else if (strcmp(a, "lin") == 0) {   /* plain fast branches in place of the 20 and 60 ms ones: 0|1, then the first branch kept; not saved */
        if (argc > 2) CapLogic::g_lin = (uint8_t)(strtol(argv[2], nullptr, 10) != 0 ? 1 : 0);
        if (argc > 3) CapLogic::g_linFrom = (uint8_t)strtol(argv[3], nullptr, 10);
        Debug::printf("  lin %u from %u\r\n", (unsigned)CapLogic::g_lin, (unsigned)CapLogic::g_linFrom);
    } else if (strcmp(a, "hys") == 0) {   /* turning-point term of the capacitor model: 0|1, not saved */
        if (argc > 2) CapLogic::g_hys = (uint8_t)(strtol(argv[2], nullptr, 10) != 0 ? 1 : 0);
        Debug::printf("  hys %u\r\n", (unsigned)CapLogic::g_hys);
    } else if (strcmp(a, "hysw") == 0) {   /* weight of one branch of it, nA per V^2, then of its plain branch, nA per V; not saved */
        if (argc > 3 && strtol(argv[2], nullptr, 10) >= 0 && strtol(argv[2], nullptr, 10) < (long)CapLogic::kLin) {
            CapLogic::g_hysW[strtol(argv[2], nullptr, 10)] = (int32_t)strtol(argv[3], nullptr, 10);
            if (argc > 4) CapLogic::g_linWh[strtol(argv[2], nullptr, 10)] = (int32_t)strtol(argv[4], nullptr, 10);
        }
        for (uint8_t k = 0u; k < CapLogic::kLin; k++) Debug::printf("  hysw %u %ld %ld\r\n", (unsigned)k, (long)CapLogic::g_hysW[k], (long)CapLogic::g_linWh[k]);
    } else if (strcmp(a, "linw") == 0) {   /* weight of one plain branch, nA per V, not saved */
        if (argc > 3 && strtol(argv[2], nullptr, 10) >= 0 && strtol(argv[2], nullptr, 10) < (long)CapLogic::kLin) {
            CapLogic::g_linW[strtol(argv[2], nullptr, 10)] = (int32_t)strtol(argv[3], nullptr, 10);
        }
        for (uint8_t k = 0u; k < CapLogic::kLin; k++) Debug::printf("  linw %u %ld\r\n", (unsigned)k, (long)CapLogic::g_linW[k]);
    } else if (strcmp(a, "soak") == 0) {   /* 1/1000 of the soak current nothing is told inside: rising, falling. 0 = off, not saved */
        if (argc > 2) CapLogic::g_soakPm[0] = CapLogic::g_soakPm[1] = (int32_t)strtol(argv[2], nullptr, 10);
        if (argc > 3) CapLogic::g_soakPm[1] = (int32_t)strtol(argv[3], nullptr, 10);
        Debug::printf("  soak band %ld up, %ld down / 1000\r\n", (long)CapLogic::g_soakPm[0], (long)CapLogic::g_soakPm[1]);
    } else if (strcmp(a, "zlins") == 0) {
        cmdZlIns(argc, argv);
    } else if (strcmp(a, "zf") == 0) {
        cmdZf(argc, argv);
    } else if (strcmp(a, "za") == 0) {
        cmdZa(argc, argv);
    } else if (strcmp(a, "step") == 0) {
        cmdStep(argc, argv);
    } else if (strcmp(a, "dmm") == 0) {
        cmdDmm(argc, argv);
    } else {
        Debug::print("  show [zl] | zero | save | load | default | pts | set | step | dmm | vt | at | lt | cap | zf\r\n");
    }
}

}  // namespace

namespace Cal {

int32_t vsetReqUv(int32_t wantUv) { return lin(s_d.vset, wantUv); }
int32_t vsetTrueUv(int32_t askedUv) { return lin(s_vinv, askedUv); }
int32_t outUvOf(uint32_t code, int32_t lawUv)
{
    const int32_t v = lin(s_vinv, lawUv);
    return s_vtOn ? v + CalMath::codeTab(s_vt.uv, CFG_VTAB_N, CFG_VTAB_SHIFT, code) : v;
}

bool tapKnown() { return s_atOn; }

int32_t tapUv(uint8_t ch, int32_t outUv)
{
    const Lin l = {s_at.of.dg, s_at.of.o * 8};
    int32_t   v = lin(l, outUv);
    if (s_atOn && outUv > 0) {
        v += CalMath::codeTab(s_at.uv, CFG_ATAB_N, CFG_ATAB_SHIFT, (uint32_t)outUv);
    }
    return ch == 0u ? v + 8 * (adsUv(0u, outUv / 8) - adsUv(1u, outUv / 8)) : v;   /* same divider: the two differ as in single readings */
}

int32_t ldoUv(int32_t pinUv) { return lin(s_d.ldo, pinUv); }
int32_t fastFixUv(uint32_t outUv) { return s_ltOn ? CalMath::codeTab(s_lt.uv, CFG_ATAB_N, CFG_ATAB_SHIFT, outUv) : 0; }
const int16_t *capNf() { return s_ctOn ? s_ct.nf : nullptr; }
int32_t adsUv(uint8_t ch, int32_t pinUv) { return lin(s_d.ads[ch & 3u], pinUv); }

uint32_t isetReqUa(uint32_t wantUa) { return CalMath::isetReq(kIsetUa, s_d.iset, s_isetG, wantUa); }

int32_t current(Rng r, int32_t raw, uint32_t outMv) { return currentUv(r, raw, outMv * 1000u); }

int32_t currentUv(Rng r, int32_t raw, uint32_t outUv)
{
    const int32_t  z     = zeroLoadNa(r, outUv);
    const uint32_t outMv = outUv / 1000u;
    if (r != High) {
        return lin(s_d.cur[r], raw) - z - s_az[r];
    }
    const int32_t c  = lin(s_d.cur[r], raw) - (z + (z < 0 ? -500 : 500)) / 1000 - s_az[r];
    const int32_t mv = outMv < CFG_CAL_HI_MIN_MV ? CFG_CAL_HI_MIN_MV : (outMv > CFG_VOUT_MAX_MV ? CFG_VOUT_MAX_MV : (int32_t)outMv);
    const int32_t k  = c < 0 ? 0 : (c > CFG_CAL_HI_KNEE_UA ? CFG_CAL_HI_KNEE_UA : c);
    return c + CFG_CAL_HI_UA_PER_V * (mv - CFG_CAL_HI_REF_MV) / 1000 * (k / 250) / (CFG_CAL_HI_KNEE_UA / 250);
}

PA_COLD void autoZero()
{
    if (s_azSt != Az::Off && s_azIdle && s_azSt != Az::LowStart && s_azSt != Az::Low) {
        s_azIdle  = false;   /* a read is under way: finish this round, then the full one */
        s_azFirst = true;
        return;
    }
    if (s_azSt != Az::Off && !s_azIdle) {
        return;
    }
    s_azSay  = false;
    s_azIdle = false;
    s_azT0   = millis();
    s_azN   = 0u;
    if (!azQuiet()) {
        s_azWhy = "output is on";   /* the last one stays in use */
        return;
    }
    s_azFirst = true;
    s_azSt    = Az::LowStart;
}

bool zeroing() { return s_azSt != Az::Off; }

void zlJumpSee(int32_t na, uint32_t uv, bool low) { zlJumpSeeIn(na, uv, low); }

void zeroAdd(uint8_t r, int32_t na)
{
    if (r > 2u) {
        return;
    }
    s_zlive[r] += na * 256;   /* clipped to 2 mA by the caller: fits 32 bits */
    if (s_zlKeep != nullptr) {
        s_zlKeep[r] = s_zlive[r];
    }
}

void zeroLearn(uint8_t r, int32_t errNa, uint32_t mv)
{
    if (r > 2u) {
        return;
    }
    const uint16_t n = s_d.zlN > CFG_CAL_ZF_N ? 0u : s_d.zlN;
    if (n < 2u || (mv > CFG_ZLIVE_BAND_LO_MV && mv < CFG_ZLIVE_BAND_HI_MV)) {
        return;
    }
    const int64_t e = errNa > CFG_ZLIVE_MAX_NA ? CFG_ZLIVE_MAX_NA : (errNa < -CFG_ZLIVE_MAX_NA ? -CFG_ZLIVE_MAX_NA : errNa);
    s_zliveN++;
    /* nA x 256 / 2^shift, rounded to nearest: the shift alone rounds down, so the learning stopped at a mean error of
     * +16 nA [V] zdrift-2 */
    constexpr uint32_t kSh = CFG_ZLIVE_SHIFT - 8u;
    constexpr int64_t  kHalf = (int64_t)1 << (kSh - 1u);
    if (s_zlN[r] < CFG_ZLIVE_FAST_N) {   /* the mean of all steps so far: e is what the value still misses */
        s_zlN[r]++;
        s_zlive[r] += (int32_t)e * 256 / (int32_t)s_zlN[r];   /* 2 mA x 256 fits 32 bits */
    } else {
        s_zlive[r] += (int32_t)((e + kHalf) >> kSh);
    }
    if (s_zlKeep != nullptr) {
        s_zlKeep[r]  = s_zlive[r];
        s_zlKeepN[r] = s_zlN[r];
    }
}

void zeroStep(int32_t na, bool low, uint32_t uv, bool calm)
{
    s_azCalm = calm;
    if (s_azSt != Az::Low || s_azHave) {
        return;
    }
    if (!low || (s_azIdle && !calm)) {
        s_azAcc   = 0;
        s_azUv    = 0;
        s_azSteps = 0u;
        return;
    }
    s_azAcc += na;
    s_azUv  += uv;
    s_azHave = ++s_azSteps >= CFG_CAL_AZ_APER_US / CFG_CAP_STEP_US;
}

bool zeroKnown(Rng r)
{
    const uint16_t n = s_d.zlN > CFG_CAL_ZL_MAX ? 0u : s_d.zlN;
    for (uint16_t k = 0u; k < n; k++) {
        if (s_d.zl[r][k] != 0) {
            return true;
        }
    }
    return false;
}

PA_COLD Ladder::Status begin()
{
    setDefaults();   /* clears the live zero: before it is taken back */
    if (s_zlKeep == nullptr) {   /* the live zero of before the reset */
        s_zlKeep  = Retain::zlive();
        s_zlKeepN = Retain::zliveN();
        for (uint8_t r = 0u; r < 3u; r++) {
            s_zlive[r] = s_zlKeep[r];
            s_zlN[r]   = s_zlKeepN[r] > CFG_ZLIVE_FAST_N ? CFG_ZLIVE_FAST_N : s_zlKeepN[r];
        }
    }
    s_calDone = false;
    Store::load(s_rec, onCal);
    return Ladder::WAIT;
}

void task()
{
    Eeprom::task();
    Store::task();
    capTask();
    if (s_azSt == Az::LowStart || s_azSt == Az::Low) {
        azLow();
    }
    if (!azQuiet()) {
        s_azQuietMs = millis();
    } else if (s_azSt == Az::Off && s_azCalm && msSince(s_azQuietMs) > CFG_CAL_AZ_REST_MS && msSince(s_azEndMs) > CFG_CAL_AZ_IDLE_MS) {
        s_azIdle  = true;   /* followed once the capacitor has given its charge back, so the next reading starts at 0 */
        s_azFirst = false;
        s_azSay   = false;
        s_azT0    = millis();
        s_azN     = 0u;
        s_azSt    = Az::LowStart;
    }
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    I2c4::task();
    task();
    if (!s_calDone || !Settings::done()) {
        Fmt::format(detail, n, "reading the EEPROM");
        return Ladder::WAIT;
    }
    if (Settings::failed()) {
        Fault::raise(FAULT_SETTINGS, Settings::seq() ? 1u : 2u, faultRuntimeSeverity(FAULT_SETTINGS));
    }
    Fmt::format(detail, n, "cal %s #%lu, settings %s #%lu", kState[s_rec.res], (unsigned long)s_rec.seq, Settings::state(),
                (unsigned long)Settings::seq());
    return (s_rec.res == Store::Bad || s_rec.res == Store::Fail || Settings::failed()) ? Ladder::WARN : Ladder::OK;
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"cal", "cal show|zero|save|load|default|set|step|dmm|vt|at", cmdCal},
    {"set", "set [save|load|default|<name> <n>]", Settings::cmd},
    {"eeprom", "eeprom [test]", Eeprom::cmd},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Cal
