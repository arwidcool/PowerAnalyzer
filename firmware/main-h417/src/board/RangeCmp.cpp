#include "board/RangeCmp.h"
#include "board/Acq.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/Adc51701.h"
#include "board/Cal.h"
#include "board/FineHold.h"
#include "board/ChargePump.h"
#include "board/OutCurrent.h"
#include "board/RangeTrip.h"
#include "board/Ovp.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

constexpr uint8_t  kHighBit  = (uint8_t)(PIN_HIGH_CMP & 15u);
constexpr uint8_t  kMidBit   = (uint8_t)(PIN_MID_CMP & 15u);
constexpr uint32_t kHighLine = 1u << kHighBit;
constexpr uint32_t kMidLine  = 1u << kMidBit;
static_assert(kHighBit < 8u && kMidBit < 8u, "comparator handler is EXTI7_0");
static_assert(kHighBit != kMidBit, "comparators share an EXTI line");
static_assert((CFG_RANGECMP_LOG & (CFG_RANGECMP_LOG - 1u)) == 0u, "log size must be a power of two");

struct Edge {
    uint32_t us;
    uint16_t code;   /* VSET code sent when the edge came */
    uint8_t  pin;    /* 0 HIGH_CMP, 1 MID_CMP */
    uint8_t  level;  /* after the edge */
};

/* sweep state */
enum class Sw : uint8_t { Off, Up, Down };
Sw       s_sw = Sw::Off;
uint16_t s_swFrom, s_swTo, s_swCode;
uint32_t s_swUs, s_swPeriod;

Edge              s_log[CFG_RANGECMP_LOG];
volatile uint32_t s_head;     /* written by the ISR */
uint32_t          s_tail;     /* written by the console */
volatile uint32_t s_lost;
volatile uint32_t s_edges[2];
uint32_t          s_lastUs;   /* time of the last printed edge */

/* mid hold: HIGH_CMP chatter holds MID until IN1 (INA_IN_MID) is clearly out of the band, or a retry */
enum class Why : uint8_t {
    None, Chatter, BandLow, BandHigh, Retry, MidCmp, LdoOff, PumpOff, RangeSet, Disabled, ToHigh, In2Low, In2Fast,
    In1Fast, ToFine
};
static_assert(CFG_HOLD_EDGES >= 2u, "chatter needs at least two edges");

bool              s_hEnabled = true;
bool              s_hHeld;          /* our view; ChargePump::held() is the pin truth */
volatile bool     s_hIsrRel;        /* the EXTI handler released it (MID_CMP fell) */
uint32_t          s_hiUs[CFG_HOLD_EDGES];   /* last HIGH_CMP edge times, written by the ISR */
volatile uint32_t s_hiIdx;          /* next slot = the oldest of the last CFG_HOLD_EDGES */
uint32_t          s_hArm;           /* s_edges[0] when the detector was armed */
Why               s_hWhyOn  = Why::None;
Why               s_hWhyOff = Why::None;
uint32_t          s_hCount;
uint32_t          s_hRetryMs = CFG_HOLD_RETRY_MS;
uint32_t          s_hOnMs;          /* when it engaged */
uint32_t          s_hOffMs;         /* when it last released */
bool              s_hQuietWait;     /* backoff reset pending */
uint32_t          s_hGen;           /* hold number: a late IN1 sample from an earlier hold is dropped */
bool              s_hReq;
uint32_t          s_hReqUs;
uint32_t          s_hSum, s_hN;
bool              s_hHaveAvg;
uint32_t          s_hAvgUv;
uint32_t          s_hFast[CFG_HOLD_MID_FAST_N];   /* fast release: last IN1 reads, uV, ring */
uint32_t          s_hFastSum;
uint32_t          s_hFastIdx;
uint32_t          s_hFastCnt;
static_assert(CFG_HOLD_MID_FAST_N >= 2u && CFG_HOLD_MID_FAST_N <= CFG_HOLD_AVG, "fast window: several reads, not a single one");
static_assert(CFG_HOLD_MID_FAST_UV < CFG_HOLD_REL_LO_UV, "fast release must sit below the band release");

/* high hold: MID_CMP chatter holds HIGH until IN2 (INA_IN_LOW, 20 mR) shows the load below the band, or a retry */
constexpr uint32_t kHiRelUv = CFG_INA_REF_UV + CFG_HOLD_HI_REL_MA * CFG_SHUNT_20MR_UV_PER_MA;
/* fast release: the last CFG_HOLD_HI_FAST_N reads, summed, below this = DUT asleep */
constexpr uint32_t kHiFastSumUv = (CFG_INA_REF_UV + CFG_HOLD_HI_FAST_MA * CFG_SHUNT_20MR_UV_PER_MA) * CFG_HOLD_HI_FAST_N;
static_assert(CFG_HOLD_HI_FAST_N >= 2u && CFG_HOLD_HI_FAST_N <= CFG_HOLD_AVG, "fast window: several reads, not a single one");
static_assert(CFG_HOLD_HI_FAST_MA < CFG_HOLD_HI_REL_MA, "fast release must sit below the normal release");

bool              s_gHeld;          /* our view; ChargePump::heldHigh() is the pin truth */
uint32_t          s_moUs[CFG_HOLD_EDGES];   /* last MID_CMP edge times, written by the ISR */
volatile uint32_t s_moIdx;          /* next slot = the oldest of the last CFG_HOLD_EDGES */
uint32_t          s_gArm;           /* s_edges[1] when the detector was armed */
Why               s_gWhyOn  = Why::None;
Why               s_gWhyOff = Why::None;
uint32_t          s_gCount;
uint32_t          s_gRetryMs = CFG_HOLD_RETRY_MS;
uint32_t          s_gOnMs;
uint32_t          s_gOffMs;
bool              s_gQuietWait;
uint32_t          s_gGen;           /* hold number: a late IN2 sample from an earlier hold is dropped */
bool              s_gReq;
uint32_t          s_gReqUs;
uint32_t          s_gSum, s_gN;
bool              s_gHaveAvg;
uint32_t          s_gAvgUa;         /* last IN2 average, uA */
bool              s_gStep;          /* leaving through forced MID (ChargePump Hold::Step) */
uint32_t          s_gStepMs;
Why               s_gStepWhy = Why::None;
uint32_t          s_gFast[CFG_HOLD_HI_FAST_N];   /* last IN2 reads, uV, ring */
uint32_t          s_gFastSum;       /* sum of the ring */
uint32_t          s_gFastIdx;       /* next slot */
uint32_t          s_gFastCnt;       /* reads in the ring, up to CFG_HOLD_HI_FAST_N */

const char *whyName(Why w)
{
    switch (w) {
    case Why::Chatter:  return "chatter";
    case Why::BandLow:  return "IN1 low";
    case Why::BandHigh: return "IN1 high";
    case Why::Retry:    return "retry";
    case Why::MidCmp:   return "MID_CMP fell";
    case Why::LdoOff:   return "LDO off";
    case Why::PumpOff:  return "pump off";
    case Why::RangeSet: return "range set";
    case Why::Disabled: return "hold off";
    case Why::ToHigh:   return "to high";
    case Why::In2Low:   return "IN2 low";
    case Why::In2Fast:  return "IN2 fast";
    case Why::In1Fast:  return "IN1 fast";
    case Why::ToFine:   return "finer range";
    default:            return "none";
    }
}

void hRearm()
{
    s_hArm = s_edges[0];   /* fresh edges only */
}

void hReleased(Why why)
{
    s_hHeld     = false;
    s_hWhyOff   = why;
    s_hOffMs    = millis();
    s_hQuietWait = true;
    s_hReq      = false;
    s_hGen++;
    hRearm();
}

void hRelease(Why why)
{
    ChargePump::holdMid(false);
    hReleased(why);
}

void onIn1(bool ok, uint8_t, uint16_t code, void *ctx)
{
    if ((uint32_t)(uintptr_t)ctx != s_hGen || !s_hHeld) {
        return;   /* from an earlier hold */
    }
    s_hReq = false;
    if (!ok) {
        return;
    }
    const uint32_t uv = Adc51701::uvOf(code);
    s_hSum += uv;
    s_hN++;
    s_hFastSum = s_hFastSum - s_hFast[s_hFastIdx] + uv;   /* running window: the oldest read drops out */
    s_hFast[s_hFastIdx] = uv;
    s_hFastIdx = (s_hFastIdx + 1u == CFG_HOLD_MID_FAST_N) ? 0u : s_hFastIdx + 1u;
    if (s_hFastCnt < CFG_HOLD_MID_FAST_N) {
        s_hFastCnt++;
    }
}

/* true = chatter: CFG_HOLD_EDGES HIGH_CMP edges since arming, the oldest of the last ones within the window */
bool hChatter()
{
    const uint32_t total = s_edges[0];
    if (total - s_hArm < CFG_HOLD_EDGES) {
        return false;
    }
    const uint32_t i  = s_hiIdx;
    const uint32_t us = s_hiUs[i];
    if (s_hiIdx != i) {
        return false;   /* an edge came in between: decide on the next pass */
    }
    return (uint32_t)(micros() - us) <= CFG_HOLD_WINDOW_MS * 1000u;
}

void hTask()
{
    const uint32_t now = millis();
    if (s_hHeld) {
        Why why = Why::None;
        if (!ChargePump::held()) {   /* cleared under us: the EXTI handler, pump off or a range command */
            why = s_hIsrRel ? Why::MidCmp : !ChargePump::pumpOn() ? Why::PumpOff : Why::RangeSet;
        } else if (!s_hEnabled) {
            why = Why::Disabled;
        } else if (!SourceEnable::cosOn()) {
            why = Why::LdoOff;
        } else if (!ChargePump::pumpOn()) {
            why = Why::PumpOff;
        } else if (ChargePump::rangeNow() != ChargePump::Range::Auto) {
            why = Why::RangeSet;
        } else if (!RangeCmp::midCmp()) {
            why = Why::MidCmp;   /* load wants HIGH and the edge was missed */
        } else if ((uint32_t)(now - s_hOnMs) >= s_hRetryMs) {
            why = Why::Retry;
        }
        if (why != Why::None) {
            hRelease(why);   /* tidies MOS_CTR1/2 too when the ISR released it */
            return;
        }
        /* IN1 average: after Ovp and OutCurrent in App::task(), only when the ADC is idle, rate-limited */
        if (s_hN >= CFG_HOLD_AVG) {
            s_hAvgUv   = s_hSum / s_hN;
            s_hHaveAvg = true;
            s_hSum     = 0u;
            s_hN       = 0u;
            if (s_hAvgUv < CFG_HOLD_REL_LO_UV) {
                hRelease(Why::BandLow);
                return;
            }
            if (s_hAvgUv > CFG_HOLD_REL_HI_UV) {
                hRelease(Why::BandHigh);
                return;
            }
        }
        if (s_hFastCnt >= CFG_HOLD_MID_FAST_N && s_hFastSum < CFG_HOLD_MID_FAST_UV * CFG_HOLD_MID_FAST_N) {
            hRelease(Why::In1Fast);   /* DUT asleep: no wait for the full average */
            return;
        }
        if (!s_hReq && (uint32_t)(now - s_hOnMs) >= CFG_HOLD_SETTLE_MS && Adc51701::up() && !Adc51701::busy() &&
            (uint32_t)(micros() - s_hReqUs) >= CFG_HOLD_AVG_PERIOD_US &&
            Adc51701::read(CFG_ADC_CH_SHUNT_2R, onIn1, (void *)(uintptr_t)s_hGen)) {
            s_hReq   = true;
            s_hReqUs = micros();
        }
        return;
    }

    if (s_hQuietWait && (uint32_t)(now - s_hOffMs) >= CFG_HOLD_QUIET_MS) {
        s_hQuietWait = false;   /* quiet since the release: start the backoff over */
        s_hRetryMs   = CFG_HOLD_RETRY_MS;
    }
    if (!s_hEnabled || !SourceEnable::cosOn() || !ChargePump::pumpOn() ||
        ChargePump::rangeNow() != ChargePump::Range::Auto || !RangeCmp::midCmp() || ChargePump::heldHigh() ||
        ChargePump::heldFine()) {
        hRearm();   /* edges seen while not eligible never count */
        return;
    }
    if (!hChatter()) {
        return;
    }
    s_hIsrRel = false;
    if (!ChargePump::holdMid(true)) {
        hRearm();
        return;
    }
    if (s_hWhyOff == Why::Retry && (uint32_t)(now - s_hOffMs) <= CFG_HOLD_WINDOW_MS * CFG_HOLD_REARM_X) {
        s_hRetryMs = (s_hRetryMs * 2u > CFG_HOLD_RETRY_MAX_MS) ? CFG_HOLD_RETRY_MAX_MS : s_hRetryMs * 2u;
    }
    s_hHeld     = true;
    s_hWhyOn    = Why::Chatter;
    s_hOnMs     = now;
    s_hQuietWait = false;
    s_hCount++;
    s_hGen++;
    s_hReq      = false;
    s_hSum      = 0u;
    s_hN        = 0u;
    memset(s_hFast, 0, sizeof(s_hFast));   /* fast window starts empty: reads only come after the settle */
    s_hFastSum  = 0u;
    s_hFastIdx  = 0u;
    s_hFastCnt  = 0u;
}

void gRearm()
{
    s_gArm = s_edges[1];   /* fresh edges only */
}

void gRelease(Why why)
{
    ChargePump::holdHigh(false);
    s_gHeld      = false;
    s_gStep      = false;
    s_gWhyOff    = why;
    s_gOffMs     = millis();
    s_gQuietWait = true;
    s_gReq       = false;
    s_gGen++;
    gRearm();
}

/* Retry and IN2 low: while held HIGH the 2 R is bypassed, so the 2 R amp (INA_IN_MID) and the HIGH_CMP filter
 * read no current. Handed straight to the comparators with MID_CMP high, HIGH_CMP selects LOW (202 R) for ms.
 * Forced MID first lets that filter see the load. Above CFG_HOLD_HI_MID_MAX_MA, or with no fresh IN2 reading,
 * hand over directly: MID_CMP (20 mR, never bypassed) selects HIGH there anyway. */
void gLeave(Why why, uint32_t now)
{
    uint32_t ma;
    if (OutCurrent::ma(ma, CFG_IOUT_MAX_AGE_MS) && ma <= CFG_HOLD_HI_MID_MAX_MA && ChargePump::stepMid()) {
        s_gStep    = true;
        s_gStepMs  = now;
        s_gStepWhy = why;
        s_gReq     = false;
        s_gGen++;   /* no IN2 sample counts during the step */
        return;
    }
    gRelease(why);
}

void onIn2(bool ok, uint8_t, uint16_t code, void *ctx)
{
    if ((uint32_t)(uintptr_t)ctx != s_gGen || !s_gHeld) {
        return;   /* from an earlier hold */
    }
    s_gReq = false;
    if (!ok) {
        return;
    }
    const uint32_t uv = Adc51701::uvOf(code);
    s_gSum += uv;
    s_gN++;
    s_gFastSum = s_gFastSum - s_gFast[s_gFastIdx] + uv;   /* running window: the oldest read drops out */
    s_gFast[s_gFastIdx] = uv;
    s_gFastIdx = (s_gFastIdx + 1u == CFG_HOLD_HI_FAST_N) ? 0u : s_gFastIdx + 1u;
    if (s_gFastCnt < CFG_HOLD_HI_FAST_N) {
        s_gFastCnt++;
    }
}

/* true = chatter: CFG_HOLD_EDGES MID_CMP edges since arming, the oldest of the last ones within the window */
bool gChatter()
{
    const uint32_t total = s_edges[1];
    if (total - s_gArm < CFG_HOLD_EDGES) {
        return false;
    }
    const uint32_t i  = s_moIdx;
    const uint32_t us = s_moUs[i];
    if (s_moIdx != i) {
        return false;   /* an edge came in between: decide on the next pass */
    }
    return (uint32_t)(micros() - us) <= CFG_HOLD_HI_WINDOW_MS * 1000u;
}

/* high hold: MID_CMP chatter -> HIGH (the lowest resistance, safe for any load); a mid hold goes straight to it */
void gTask()
{
    const uint32_t now = millis();
    if (s_gHeld) {
        Why why = Why::None;
        if (!ChargePump::heldHigh()) {   /* cleared under us: pump off or a range command */
            why = !ChargePump::pumpOn() ? Why::PumpOff : Why::RangeSet;
        } else if (!s_hEnabled) {
            why = Why::Disabled;
        } else if (!SourceEnable::cosOn()) {
            why = Why::LdoOff;
        } else if (!ChargePump::pumpOn()) {
            why = Why::PumpOff;
        } else if (ChargePump::rangeNow() != ChargePump::Range::Auto) {
            why = Why::RangeSet;
        } else if (s_gStep) {
            if ((uint32_t)(now - s_gStepMs) >= CFG_HOLD_HI_MID_MS) {
                why = s_gStepWhy;   /* forced MID done: the comparators take over */
            }
        } else if ((uint32_t)(now - s_gOnMs) >= s_gRetryMs) {
            gLeave(Why::Retry, now);   /* also brings LOW back when the load went to microamps */
            return;
        }
        if (why != Why::None) {
            gRelease(why);
            return;
        }
        if (s_gStep) {
            return;
        }
        /* IN2 average: after Ovp and OutCurrent in App::task(), only when the ADC is idle, rate-limited */
        if (s_gN >= CFG_HOLD_AVG) {
            const uint32_t avgUv = s_gSum / s_gN;
            s_gAvgUa   = avgUv > CFG_INA_REF_UV ? Fix::mulDiv<1000u, CFG_SHUNT_20MR_UV_PER_MA, CFG_VREF_UV>(avgUv - CFG_INA_REF_UV) : 0u;
            s_gHaveAvg = true;
            s_gSum     = 0u;
            s_gN       = 0u;
            if (avgUv < kHiRelUv) {
                gLeave(Why::In2Low, now);
                return;
            }
        }
        if (s_gFastCnt >= CFG_HOLD_HI_FAST_N && s_gFastSum < kHiFastSumUv) {
            gLeave(Why::In2Fast, now);   /* DUT asleep: no wait for the full average */
            return;
        }
        if (!s_gReq && (uint32_t)(now - s_gOnMs) >= CFG_HOLD_HI_SETTLE_MS && Adc51701::up() && !Adc51701::busy() &&
            (uint32_t)(micros() - s_gReqUs) >= CFG_HOLD_AVG_PERIOD_US &&
            Adc51701::read(CFG_ADC_CH_SHUNT_20MR, onIn2, (void *)(uintptr_t)s_gGen)) {
            s_gReq   = true;
            s_gReqUs = micros();
        }
        return;
    }

    if (s_gQuietWait && (uint32_t)(now - s_gOffMs) >= CFG_HOLD_QUIET_MS) {
        s_gQuietWait = false;   /* quiet since the release: start the backoff over */
        s_gRetryMs   = CFG_HOLD_RETRY_MS;
    }
    if (!s_hEnabled || !SourceEnable::cosOn() || !ChargePump::pumpOn() ||
        ChargePump::rangeNow() != ChargePump::Range::Auto || ChargePump::heldFine()) {
        gRearm();   /* edges seen while not eligible never count */
        return;
    }
    if (!gChatter()) {
        return;
    }
    const bool fromMid = s_hHeld;
    if (!ChargePump::holdHigh(true)) {
        gRearm();
        return;
    }
    if (fromMid) {
        hReleased(Why::ToHigh);   /* the mid hold is over: high replaced it without a comparator gap */
    }
    if ((s_gWhyOff == Why::Retry || s_gWhyOff == Why::In2Low || s_gWhyOff == Why::In2Fast) &&   /* chatter back: early */
        (uint32_t)(now - s_gOffMs) <= CFG_HOLD_HI_WINDOW_MS * CFG_HOLD_REARM_X) {
        s_gRetryMs = (s_gRetryMs * 2u > CFG_HOLD_RETRY_MAX_MS) ? CFG_HOLD_RETRY_MAX_MS : s_gRetryMs * 2u;
    }
    s_gHeld      = true;
    s_gWhyOn     = Why::Chatter;
    s_gOnMs      = now;
    s_gQuietWait = false;
    s_gCount++;
    s_gGen++;
    s_gReq       = false;
    s_gSum       = 0u;
    s_gN         = 0u;
    memset(s_gFast, 0, sizeof(s_gFast));   /* fast window starts empty: reads only come after the settle */
    s_gFastSum   = 0u;
    s_gFastIdx   = 0u;
    s_gFastCnt   = 0u;
}

/* F20: FineHold decides, RangeTrip releases in hardware */
FineHold s_low({CFG_FINE_LOW_UA, CFG_FINE_LOW_SUM_UA, CFG_FINE_LOW_SPREAD_UA, CFG_FINE_LOW_SETTLE_MS});
FineHold s_mid({CFG_FINE_MID_UA, CFG_FINE_MID_SUM_UA, CFG_FINE_MID_SPREAD_UA, CFG_FINE_MID_SETTLE_MS});
bool     s_fineEn = true;
uint32_t s_fineSeq;

void fineOver() { ChargePump::releaseHoldIsr(); }   /* trip interrupt: the pin is low already, this keeps it there */

/* ADC code of a raw reading in nA on the INA_REF pedestal: LOW 4 uV per nA, MID 1 uV per 25 nA */
uint16_t rawCode(Cal::Rng r, uint32_t na)
{
    const uint32_t uv = CFG_INA_REF_UV + (r == Cal::Low ? na * (CFG_SHUNT_200R_NV_PER_UA / 1000000u)
                                                        : na / (1000000u / CFG_SHUNT_2R_NV_PER_UA));
    return (uint16_t)Fix::mulDiv<2048u, 78125u, CFG_VREF_UV - 100u>(uv);   /* 65536 / 2.5 V */
}
static_assert(CFG_VREF_UV == 2500000u && CFG_ADC_BITS == 16u, "rawCode scale");
static_assert(CFG_INA_REF_UV + CFG_FINE_LOW_WIDE_NA * (CFG_SHUNT_200R_NV_PER_UA / 1000000u) < CFG_VREF_UV - 100u, "LOW wide limit");
static_assert(CFG_INA_REF_UV + CFG_FINE_MID_WIDE_NA / (1000000u / CFG_SHUNT_2R_NV_PER_UA) < CFG_VREF_UV - 100u, "MID wide limit");

constexpr uint32_t wideNa(Cal::Rng r) { return r == Cal::Low ? CFG_FINE_LOW_WIDE_NA : CFG_FINE_MID_WIDE_NA; }

/* Raw code where the corrected current reaches the limit at this OUT+: the limit plus what the calibration takes off. */
uint16_t limitCode(Cal::Rng r, int32_t limitUa, uint32_t outMv)
{
    const int32_t na  = limitUa * 1000;
    const int32_t raw = 2 * na - Cal::current(r, na, outMv);
    return rawCode(r, raw <= 0 ? 0u : (uint32_t)raw > wideNa(r) ? wideNa(r) : (uint32_t)raw);
}

/* One range: r = the range to hold. Ranges go in order: LOW only from MID, MID only from HIGH. */
void fineStep(FineHold &f, Cal::Rng r, FineHold::In in, uint32_t mv)
{
    const ChargePump::Hold h    = r == Cal::Low ? ChargePump::Hold::Low : ChargePump::Hold::Fine;
    const Cal::Rng         from = r == Cal::Low ? Cal::Mid : Cal::High;
    in.ok      = in.ok && Cal::zeroKnown(r) && Cal::zeroKnown(from);
    in.coarser = OutCurrent::range() == (uint8_t)from && !s_gStep;
    in.held    = ChargePump::holdNow() == h;
    in.cmpFine = r == Cal::Low ? RangeCmp::decided() == RangeCmp::Range::Low : RangeCmp::decided() != RangeCmp::Range::High;
    in.zeroUa  = -Cal::current(r, 0, mv) / 1000;
    switch (f.step(in)) {
    case FineHold::Out::Engage: {
        const bool fromMid = s_hHeld, fromHigh = s_gHeld;
        const bool done = ChargePump::holdFine(h) && Acq::watch(rawCode(r, wideNa(r)), fineOver);
        if (!done) {
            f.refused();
            Acq::unwatch();
            ChargePump::releaseFine();
        }
        if (fromMid) {
            hReleased(Why::ToFine);   /* the chatter hold is over: its pins are taken */
        }
        if (fromHigh) {
            gRelease(Why::ToFine);
        }
        if (r == Cal::Low) {
            s_mid.replaced();
        }
        return;
    }
    case FineHold::Out::Release:
        Acq::unwatch();
        ChargePump::releaseFine();   /* tidies MOS_CTR1/2 too when the trip released it */
        return;
    default:
        break;
    }
    if (f.on() && f.settled(in.nowMs)) {
        Acq::watchLimit(limitCode(r, f.limitUa(in.zeroUa), mv));   /* follows OUT+ */
    }
}

void fineTask()
{
    uint32_t mv = 0u, seq = 0u;
    const bool outOk = Ovp::outMv(mv, CFG_FINE_BACK_MS);
    FineHold::In in = {};
    in.nowMs  = millis();
    in.ua     = (int32_t)OutCurrent::ua(seq);
    in.fresh  = seq != s_fineSeq;
    s_fineSeq = seq;
    in.ok     = s_fineEn && s_hEnabled && outOk && RangeTrip::ok() && SourceEnable::cosOn() && ChargePump::pumpOn() &&
            ChargePump::rangeNow() == ChargePump::Range::Auto && Acq::running();
    in.target = Setpoints::vsetUserCode();
    const int32_t away = (int32_t)Setpoints::vsetCode() - (int32_t)Setpoints::vsetTargetCode();
    in.moving = away > (int32_t)CFG_FINE_MOVING_CODES || away < -(int32_t)CFG_FINE_MOVING_CODES;
    if (!s_low.on()) {
        fineStep(s_mid, Cal::Mid, in, mv);
    }
    if (!s_mid.on() || ChargePump::holdNow() == ChargePump::Hold::Fine) {
        fineStep(s_low, Cal::Low, in, mv);
    }
}

PA_COLD void cmdHold(uint8_t argc, char **argv)
{
    if (argc >= 2) {
        if (strcmp(argv[1], "on") == 0) {
            s_hEnabled = true;
            hRearm();
            gRearm();
        } else if (strcmp(argv[1], "off") == 0) {
            s_hEnabled = false;
            if (s_hHeld) {
                hRelease(Why::Disabled);
            }
            if (s_gHeld) {
                gRelease(Why::Disabled);
            }
        } else {
            Debug::printf("  hold [on|off]\r\n");
            return;
        }
    }
    char a[CFG_FIXED_WIDTH];
    Debug::printf("  low/mid:  %s | on %s, off %s | count %lu, retry %lu ms, IN1 avg %s mV\r\n",
                  !s_hEnabled ? "hold off" : s_hHeld ? "held mid" : "not held", whyName(s_hWhyOn),
                  whyName(s_hWhyOff), (unsigned long)s_hCount, (unsigned long)s_hRetryMs,
                  s_hHaveAvg ? Debug::fixed(a, sizeof(a), (int32_t)s_hAvgUv, 3) : "none");
    uint32_t ma;
    char     m[CFG_FIXED_WIDTH];
    if (OutCurrent::ma(ma, CFG_IOUT_MAX_AGE_MS)) {
        Fmt::format(m, sizeof(m), "%lu", (unsigned long)ma);
    } else {
        Fmt::format(m, sizeof(m), "none");
    }
    Debug::printf("  mid/high: %s | on %s, off %s | count %lu, retry %lu ms, IN2 avg %s mA, now %s mA\r\n",
                  !s_hEnabled ? "hold off" : s_gStep ? "leaving via mid" : s_gHeld ? "held high" : "not held",
                  whyName(s_gWhyOn), whyName(s_gWhyOff), (unsigned long)s_gCount, (unsigned long)s_gRetryMs,
                  s_gHaveAvg ? Debug::fixed(a, sizeof(a), (int32_t)s_gAvgUa, 3) : "none", m);
}

void push(uint8_t pin, uint8_t level)
{
    const uint32_t h = s_head;
    if (h - s_tail >= CFG_RANGECMP_LOG) {
        s_lost = s_lost + 1u;
        return;
    }
    s_log[h & (CFG_RANGECMP_LOG - 1u)] = {micros(), Setpoints::vsetCode(), pin, level};
    s_head = h + 1u;
}

PA_COLD void cmdCmp(uint8_t argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "clear") == 0) {
        s_tail = s_head;
        s_lost = 0u;
        s_edges[0] = 0u;
        s_edges[1] = 0u;
        Debug::printf("  cleared\r\n");
        return;
    }
    Debug::printf("  HIGH_CMP %s, MID_CMP %s: range %s | edges %lu / %lu, lost %lu\r\n",
                  RangeCmp::highCmp() ? "high" : "low", RangeCmp::midCmp() ? "high" : "low",
                  RangeCmp::name(RangeCmp::decided()), (unsigned long)s_edges[0], (unsigned long)s_edges[1],
                  (unsigned long)s_lost);
    const uint32_t head = s_head;
    uint32_t       shown = 0u;
    while (s_tail != head && shown < CFG_RANGECMP_PRINT_MAX) {   /* bounded: at most one log's worth */
        const Edge e = s_log[s_tail & (CFG_RANGECMP_LOG - 1u)];
        s_tail++;
        shown++;
        const uint32_t mv = Ovp::codeMv(e.code);
        Debug::printf("   %10lu us  +%8lu us  %s %s  code %5u  %2lu.%03lu V\r\n", (unsigned long)e.us,
                      (unsigned long)(e.us - s_lastUs), e.pin ? "MID_CMP " : "HIGH_CMP", e.level ? "rises" : "falls",
                      (unsigned)e.code, (unsigned long)(mv / 1000u), (unsigned long)(mv % 1000u));
        s_lastUs = e.us;
    }
    if (s_tail != head) {
        Debug::printf("   %lu more: 'cmp' again\r\n", (unsigned long)(head - s_tail));
    }
}

PA_COLD void cmdSweep(uint8_t argc, char **argv)
{
    uint32_t a, b, us = CFG_SWEEP_US_DEFAULT;
    if (argc >= 2 && strcmp(argv[1], "stop") == 0) {
        s_sw = Sw::Off;
        Debug::printf("  sweep stopped at code %u\r\n", (unsigned)s_swCode);
        return;
    }
    if (argc < 3 || !Setpoints::parseMilli(argv[1], a) || !Setpoints::parseMilli(argv[2], b) || a >= b ||
        b > CFG_VOUT_MAX_MV || (argc >= 4 && (!Setpoints::parseMilli(argv[3], us) || (us /= 1000u) < CFG_SWEEP_US_MIN))) {
        Debug::printf("  usage: sweep <from V> <to V> [us per code, min %u] | sweep stop\r\n", (unsigned)CFG_SWEEP_US_MIN);
        return;
    }
    if (!SourceEnable::cosOn()) {
        Debug::printf("  refused: LDO off\r\n");
        return;
    }
    s_swFrom   = Setpoints::codeForMv(a);
    s_swTo     = Setpoints::codeForMv(b);
    s_swCode   = s_swFrom;
    s_swPeriod = us;
    Setpoints::vsetRaw(s_swCode);   /* ramped there at 1 V/ms first */
    s_swUs = micros();
    s_sw   = Sw::Up;
    Debug::printf("  sweep codes %u -> %u -> %u, %lu us per code, %lu ms each way\r\n", (unsigned)s_swFrom,
                  (unsigned)s_swTo, (unsigned)s_swFrom, (unsigned long)us,
                  (unsigned long)((uint32_t)(s_swTo - s_swFrom) * us / 1000u));
}

}  // namespace

void RangeCmp::task()
{
    gTask();   /* first: MID_CMP chatter takes a mid hold straight to high */
    fineTask();
    hTask();
    if (s_sw == Sw::Off) {
        return;
    }
    if (!SourceEnable::cosOn() || Setpoints::vsetTargetCode() != s_swCode) {
        s_sw = Sw::Off;   /* LDO off or someone else set VSET: give up the setpoint */
        Debug::printf("  sweep aborted at code %u\r\n", (unsigned)s_swCode);
        return;
    }
    if (Setpoints::vsetCode() != s_swCode || (uint32_t)(micros() - s_swUs) < s_swPeriod) {
        return;   /* last step not out yet, or not due */
    }
    s_swUs = micros();
    if (s_sw == Sw::Up) {
        if (s_swCode < s_swTo) {
            s_swCode++;
        } else {
            s_sw = Sw::Down;
        }
    } else if (s_swCode > s_swFrom) {
        s_swCode--;
    } else {
        s_sw = Sw::Off;
        Debug::printf("  sweep done\r\n");
        return;
    }
    Setpoints::vsetRaw(s_swCode);
}

extern "C" void EXTI7_0_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void EXTI7_0_IRQHandler(void)
{
    const uint32_t f = EXTI->INTFR & (kHighLine | kMidLine);
    EXTI->INTFR = f;
    if (f & kMidLine) {
        if (!digitalRead(PIN_MID_CMP) && (ChargePump::held() || ChargePump::heldLow())) {
            s_hIsrRel = ChargePump::held();
            ChargePump::releaseHoldIsr();   /* load wants HIGH: the comparators take over now */
        }
    }
    if (f & kHighLine) {
        const uint32_t i = s_hiIdx;
        s_hiUs[i] = micros();
        s_hiIdx   = (i + 1u == CFG_HOLD_EDGES) ? 0u : i + 1u;
        s_edges[0] = s_edges[0] + 1u;
        push(0u, (uint8_t)(digitalRead(PIN_HIGH_CMP) != 0));
    }
    if (f & kMidLine) {
        const uint32_t i = s_moIdx;
        s_moUs[i] = micros();
        s_moIdx   = (i + 1u == CFG_HOLD_EDGES) ? 0u : i + 1u;
        s_edges[1] = s_edges[1] + 1u;
        push(1u, (uint8_t)(digitalRead(PIN_MID_CMP) != 0));
    }
    Acq::rangeChanged();   /* S12: the stream follows the comparators at once */
}

bool RangeCmp::highCmp() { return digitalRead(PIN_HIGH_CMP) != 0; }
bool RangeCmp::midCmp() { return digitalRead(PIN_MID_CMP) != 0; }

void RangeCmp::extend(bool on) { s_fineEn = on; }   /* fineTask() releases */

void RangeCmp::letGo()
{
    if (ChargePump::heldFine()) {
        Acq::unwatch();
        ChargePump::releaseFine();   /* fineTask() sees the new setpoint and settles again */
    }
}

PA_COLD void RangeCmp::extendReport()
{
    static const char *const kWhy[] = {"none", "load", "setpoint", "not allowed", "comparators"};
    uint32_t mv = 0u;
    Ovp::outMv(mv, CFG_IOUT_MAX_AGE_MS);
    const char *state = !s_fineEn ? "off"
                      : !RangeTrip::ok() ? "off, the TIM1 trip failed its boot test"
                      : !Cal::zeroKnown(Cal::Mid) ? "waits for 'cal step zl'"
                      : !Acq::running() ? "waits for 'acq start'"
                      : ChargePump::heldLow() ? "holds low" : ChargePump::heldFine() ? "holds mid" : "ready";
    Debug::printf("  extend: %s | OUT+ %lu mV\r\n", state, (unsigned long)mv);
    for (uint8_t k = 0u; k < 2u; k++) {
        const FineHold &f = k == 0u ? s_low : s_mid;
        const Cal::Rng  r = k == 0u ? Cal::Low : Cal::Mid;
        Debug::printf("  %s: limit %ld uA, holds %lu, last release %s, rest %lu ms\r\n", k == 0u ? "low" : "mid",
                      (long)f.limitUa(-Cal::current(r, 0, mv) / 1000), (unsigned long)f.count(), kWhy[(uint8_t)f.why()],
                      (unsigned long)f.restMs());
    }
}

RangeCmp::Range RangeCmp::decided()
{
    if (!midCmp()) {
        return Range::High;   /* 2 R bypass asserted */
    }
    return highCmp() ? Range::Low : Range::Mid;
}

const char *RangeCmp::name(Range r)
{
    return r == Range::High ? "high" : r == Range::Mid ? "mid" : "low";
}

PA_COLD Ladder::Status RangeCmp::begin()
{
    pinMode(PIN_HIGH_CMP, INPUT);   /* comparator outputs drive the pins */
    pinMode(PIN_MID_CMP, INPUT);
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_AFIO, ENABLE);
    GPIO_EXTILineConfig((uint8_t)(PIN_HIGH_CMP >> 4), kHighBit);
    GPIO_EXTILineConfig((uint8_t)(PIN_MID_CMP >> 4), kMidBit);
    EXTI->RTENR |= kHighLine | kMidLine;
    EXTI->FTENR |= kHighLine | kMidLine;
    EXTI->INTFR  = kHighLine | kMidLine;
    EXTI->INTENR |= kHighLine | kMidLine;
    s_tail   = s_head;
    s_lastUs = micros();
    NVIC_EnableIRQ(EXTI7_0_IRQn);
    return Ladder::OK;
}

PA_COLD Ladder::Status RangeCmp::verify(char *detail, size_t n)
{
    const uint32_t both = kHighLine | kMidLine;
    if ((EXTI->INTENR & both) != both || (EXTI->RTENR & both) != both || (EXTI->FTENR & both) != both) {
        Fmt::format(detail, n, "comparator interrupts not armed");
        return Ladder::FAIL;
    }
    if (pinModeRead(PIN_HIGH_CMP) != INPUT || pinModeRead(PIN_MID_CMP) != INPUT) {
        Fmt::format(detail, n, "comparator pins not inputs");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "HIGH_CMP %s, MID_CMP %s: %s, %lu edges%s", highCmp() ? "high" : "low",
             midCmp() ? "high" : "low", name(decided()), (unsigned long)(s_edges[0] + s_edges[1]),
             ChargePump::held() ? ", held mid" : ChargePump::heldHigh() ? ", held high" : "");
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd RangeCmp::cmds[] = {
    {"cmp", "cmp [clear]: comparator levels and edge log", cmdCmp},
    {"hold", "hold [on|off]: range chatter hold", cmdHold},
    {"sweep", "sweep <from V> <to V> [us/code] | stop: VSET code sweep", cmdSweep},
};
const uint8_t RangeCmp::kCmdCount = (uint8_t)(sizeof(RangeCmp::cmds) / sizeof(RangeCmp::cmds[0]));
