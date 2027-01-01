#include "pa_irq.h"
#include "board/OutputSeq.h"
#include "board/RangeCmp.h"
#include "board/OverRange.h"
#include "board/Acq.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/Adc51701.h"
#include "board/Cal.h"
#include "board/ChargePump.h"
#include "board/FastRange.h"
#include "board/Gates.h"
#include "board/MoveWait.h"
#include "board/OutCurrent.h"
#include "board/PassMeter.h"
#include "board/Recharge.h"
#include "board/RangeTrip.h"
#include "board/Relay.h"
#include "board/Ovp.h"
#include "board/Settings.h"
#include "board/Setpoints.h"
#include "board/SlotLogic.h"
#include "board/SoftRange.h"
#include "board/SourceEnable.h"
#include "board/Spi2.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "fixmath.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_pins.h"
#include "pa_cold.h"

volatile bool Gates::g_fast = false;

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

/* The gate parts (board/Gates.h) */
FastRange         s_fast;
PartsGuard        s_parts;
volatile bool     s_partsWrong;     /* found out: said once in task() */
volatile bool     s_wide;           /* LOW just came in: its trip at full scale until s_wideUs + CFG_FAST_WIDE_US */
volatile uint32_t s_wideUs;
volatile bool     s_lead;           /* the set voltage has started its wave, the pins follow */
volatile uint32_t s_leadUs;
volatile int32_t  s_ownUa;          /* the board's own draw in LOW */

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
volatile uint32_t s_hiMs;                   /* millis() at the newest one: micros() wraps after 71.6 min and an old edge then reads as new (26.199) */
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
volatile uint32_t s_moMs;                   /* millis() at the newest one */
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

PA_COLD void hRelease(Why why)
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
    return (uint32_t)(micros() - us) <= CFG_HOLD_WINDOW_MS * 1000u && msSince(s_hiMs) <= CFG_HOLD_WINDOW_MS + 1u;
}

/* While the mid hold stands: only with the software auto-range off or not yet running */
PA_COLD void hHeld(uint32_t now)
{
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
        usSince(s_hReqUs) >= CFG_HOLD_AVG_PERIOD_US &&
        Adc51701::read(CFG_ADC_CH_SHUNT_2R, onIn1, (void *)(uintptr_t)s_hGen)) {
        s_hReq   = true;
        s_hReqUs = micros();
    }
}

PA_COLD void hEngage(uint32_t now)
{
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

void hTask()
{
    const uint32_t now = millis();
    if (s_hHeld) {
        hHeld(now);
        return;
    }

    if (s_hQuietWait && (uint32_t)(now - s_hOffMs) >= CFG_HOLD_QUIET_MS) {
        s_hQuietWait = false;   /* quiet since the release: start the backoff over */
        s_hRetryMs   = CFG_HOLD_RETRY_MS;
    }
    if (!s_hEnabled || Gates::fast() || !SourceEnable::cosOn() || !ChargePump::pumpOn() ||
        ChargePump::rangeNow() != ChargePump::Range::Auto || !RangeCmp::midCmp() || ChargePump::heldHigh() ||
        ChargePump::heldFine()) {
        hRearm();   /* edges seen while not eligible never count */
        return;
    }
    if (!hChatter()) {
        return;
    }
    hEngage(now);
}

void gRearm()
{
    s_gArm = s_edges[1];   /* fresh edges only */
}

PA_COLD void gRelease(Why why)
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
PA_COLD void gLeave(Why why, uint32_t now)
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
    return (uint32_t)(micros() - us) <= CFG_HOLD_HI_WINDOW_MS * 1000u && msSince(s_moMs) <= CFG_HOLD_HI_WINDOW_MS + 1u;
}

PA_COLD void gHeld(uint32_t now)
{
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
        usSince(s_gReqUs) >= CFG_HOLD_AVG_PERIOD_US &&
        Adc51701::read(CFG_ADC_CH_SHUNT_20MR, onIn2, (void *)(uintptr_t)s_gGen)) {
        s_gReq   = true;
        s_gReqUs = micros();
    }
}

PA_COLD void gEngage(uint32_t now)
{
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

/* high hold: MID_CMP chatter -> HIGH (the lowest resistance, safe for any load); a mid hold goes straight to it */
void gTask()
{
    const uint32_t now = millis();
    if (s_gHeld) {
        gHeld(now);
        return;
    }

    if (s_gQuietWait && (uint32_t)(now - s_gOffMs) >= CFG_HOLD_QUIET_MS) {
        s_gQuietWait = false;   /* quiet since the release: start the backoff over */
        s_gRetryMs   = CFG_HOLD_RETRY_MS;
    }
    if (!s_hEnabled || Gates::fast() || !SourceEnable::cosOn() || !ChargePump::pumpOn() ||
        ChargePump::rangeNow() != ChargePump::Range::Auto || ChargePump::heldFine()) {
        gRearm();   /* edges seen while not eligible never count */
        return;
    }
    if (!gChatter()) {
        return;
    }
    gEngage(now);
}

/* Software auto-range. Up: RangeTrip on the first sample over the limit, softUp() in its interrupt.
 * Down: SoftRange on the newest samples, softPair() in their DMA interrupt. Always one range at a time. */
SoftRange s_soft;
volatile uint32_t s_ups, s_downs;
volatile bool     s_midNew;   /* MID just out of LOW: over the limit can be the recharge of OUT+ */
uint32_t          s_rcPairs;  /* LOW's last two pairs of samples, their means, the newer one in the lower half. 0: none */
uint32_t          s_rcUs;     /* the pins went to MID, and LOW's level before (Recharge.h), 0: not known */
uint16_t          s_rcLow;
bool              s_rcOk;     /* OUT+ is where the table holds */
volatile uint16_t s_lateCode[2];  /* into LOW, MID while its shunt is still bypassed: codes of the range above */
volatile uint16_t s_upCode[2];   /* LOW, MID: the trip limit */
volatile uint16_t s_riseCode;    /* MID after a rise: LOW from under this */
uint16_t s_riseMean;   /* MID to LOW after a rise: the 0.6 ms mean that says so, for the wave. In the two 0.1 ms means of steady() the noise alone refused LOW for 50 ms [V] 26.1188. Without a wave the swing is larger [V] 26.1190 */
SoftRange::Lim    s_dn[2];       /* out of MID, out of HIGH */
uint16_t             s_sure;       /* MID code LOW surely reads: for the tries after a failed one. Written with s_dn */
volatile bool     s_dnOk;
volatile bool     s_move;        /* a setpoint move has the range */
volatile bool     s_moveUp;
bool              s_riseBack;    /* HIGH to MID once since the last rise began */
volatile bool     s_moveSlow;    /* a small fall, slow enough for MID */
MoveWait          s_wait;        /* the move is still in LOW */
volatile uint32_t s_lowN;        /* halves in a row at MID's lower end */
uint16_t          s_hiMean;      /* HIGH's mean as MID was tried in a fall */
uint16_t          s_hiNeed;      /* MID was at its lower end then: the next try needs a mean over this. 0 none */
volatile uint32_t s_moveUs;      /* the ramp was still going */
uint8_t           s_underN;      /* after OFF: pairs of samples in a row at the lower end */
volatile uint32_t s_moveTail = CFG_MOVE_TAIL_US;
volatile uint32_t s_softUs;      /* the last change down */
volatile bool     s_back;        /* in LOW after a move: back to MID if the current is under LOW's lower end */
volatile uint32_t s_backUs;
volatile uint32_t s_backN;       /* times back in this move */
volatile uint32_t s_backs;       /* since the start */
/* LOW's amplifier at its lower end: MID's amplifier is read and the pins stay in LOW, the shunts are in series (as board/OverRange.h does for a
 * fixed range). No pin moves, so nothing swings and nothing is charged: going back to MID with the pins made +85 uA for 5 ms, the next way into
 * LOW threw itself out, 40 times after every fall, a spike each [V] m227 */
volatile bool     s_peek;
bool              s_ampOnly;     /* the change that settles now moved no pin */
uint32_t          s_peekUs;      /* since then */
uint8_t           s_pkLow;
bool              s_pkFirst;     /* the way into LOW that settles now comes from a fall: MID's amplifier through its swing */
uint8_t           s_backRun;     /* pairs in a row at LOW's end after the swing */
uint16_t          s_endRun;      /* pairs in a row LOW's amplifier is at its end */
uint8_t           s_age;         /* whole pairs of samples since the amplifier changed or a DAC write paused them. At the lower end a code is 0, as one not filled yet */
volatile uint16_t s_peekUp, s_peekDn;   /* MID codes of LOW's limit, up and back */
volatile bool     s_fall;        /* the set voltage goes down: our own capacitor gives current back */
volatile uint32_t s_fallUs;
enum : uint8_t { kTimeOff, kTimeUp, kTimeDown, kTimeHigh };   /* High: up out of MID */
volatile uint8_t  s_tArm;        /* 'range time' */
volatile bool     s_tHave;
Acq::Mark s_tMark;
uint8_t   s_tBy;
uint16_t  s_tLimit;
volatile bool s_wHave;           /* every switch up, one at a time: CURR:RANG:TIME? */
Acq::Mark s_wMark;
uint16_t  s_wLimit;
uint32_t  s_worstNs;

/* by: 0 up out of LOW, 3 up out of MID, 1 down, 2 HIGH_CMP. limit: the code the samples crossed. */
void timeMark(uint8_t by, uint16_t limit)
{
    if (s_tArm == (by == 1u ? kTimeDown : kTimeUp) || (s_tArm == kTimeHigh && by == 3u)) {
        s_tMark  = Acq::mark();
        s_tBy    = by;
        s_tLimit = limit;
        s_tArm   = kTimeOff;
        s_tHave  = true;
    }
}

constexpr uint32_t wideNa(Cal::Rng r) { return r == Cal::Low ? CFG_FINE_LOW_WIDE_NA : CFG_FINE_MID_WIDE_NA; }
using Acq::kNoTrip;

/* ADC code of a pin this far over INA_REF, uV; an offset can be under it */
constexpr uint16_t pinCode(int32_t uv)
{
    uv += (int32_t)CFG_INA_REF_UV;
    return (uint16_t)Fix::mulDiv<2048u, 78125u, CFG_VREF_UV - 100u>(uv > 0 ? (uint32_t)uv : 0u);   /* 65536 / 2.5 V */
}

/* ADC code of a raw reading in nA on the INA_REF pedestal: LOW 4 uV per nA, MID 1 uV per 25 nA */
constexpr uint16_t rawCode(Cal::Rng r, int32_t na)
{
    return pinCode(r == Cal::Low ? na * (int32_t)(CFG_SHUNT_200R_NV_PER_UA / 1000000u)
                                 : Fix::divS<1000000u / CFG_SHUNT_2R_NV_PER_UA>(na));
}
void softPair(const uint16_t *w, uint8_t half);
bool softDue(uint16_t code);
void peekOn();

/* 'range log': what the software range did and when, read on the console. Nothing here decides anything.
 * m move starts (1 up, 2 slow, 4 more) | s the set voltage moves 1, stands 0 | u one range up (to 1 MID, 2 HIGH; +16 x why: 0 trip,
 * 1 LOW at its lower end after a move, 2 lower end at rest, 3 MID's lower end in a fall, 4 a move's own range, 5 LOW waited) |
 * d down into range | g gate empty | w a mean in MID (16) or HIGH: 0 stay, 1 down, 2 free, 3 at rest */
struct Tr {
    uint32_t us;
    uint16_t code;
    uint8_t  kind, aux;
};
Tr                s_tr[CFG_RANGE_TRACE];
volatile uint32_t s_trN = CFG_RANGE_TRACE;   /* full = off until 'range log clear' */
uint32_t          s_trShown;
uint8_t           s_trWhy;
bool              s_trMoves;
uint32_t          s_trWin;

void tr(char kind, uint8_t aux, uint16_t code)
{
    uint32_t irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __disable_irq();
    const uint32_t n = s_trN;
    if (n < CFG_RANGE_TRACE) {
        s_tr[n] = {micros(), code, (uint8_t)kind, aux};
        s_trN   = n + 1u;
    }
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
}

/* The output rises: its own capacitor takes 12 to 36 mA. MID reads 58, so the trip stands there in every path (owner 12-26: no HIGH for it). */
inline bool rising() { return s_move && s_moveUp; }

/* Current may come back into the unit: after OFF until the relay opens, and from the start of a fall of the set voltage until LOW has read
 * it for CFG_FALL_BACK_US: the capacitor gives some for 0.1 s and more after the voltage stands [V] 26.1183. Then LOW and MID are left at their lower end too (owner 12-27: always the right range, up or
 * down). Never outside that: in m192 it counted always, and rises jumped [V] 26.1147. */
inline bool flowsBack()
{
    if (Relay::holding()) {
        s_fall = false;   /* it began with OFF: left standing, the next start counted as a fall, 13 changes [V] 26.1185 */
        return true;
    }
    if (!s_fall || !SourceEnable::cosOn() || (Setpoints::moving() && Setpoints::rising())) {
        s_fall = false;
        return false;
    }
    const uint32_t now = micros();
    if (Setpoints::moving() || (s_move && !s_moveUp)) {
        s_fallUs = now;
    } else if (now - s_fallUs > CFG_FALL_BACK_US) {
        s_fall = false;
    }
    return s_fall;
}

/* No change to LOW after all, or LOW left again: the set voltage back at once */
void leadEnd()
{
    s_lead = false;
    s_riseMean = 0u;
    s_wide = false;
    Setpoints::liftStop();
}

/* The 200 R was still bypassed: the old parts, the old waits. The setting stays */
void partsOld()
{
    Gates::g_fast = false;
    s_partsWrong  = true;
}

/* Trip interrupt: one range up. The comparators' filters need up to a millisecond for the same load. */
void softUp()
{
    const ChargePump::Hold h = ChargePump::holdNow();
    if (h == ChargePump::Hold::Top) {   /* never due: the pin is forced there. The way down stays alive all the same */
        (void)Acq::watch(kNoTrip, softUp, softPair, softDue);
        return;
    }
    if (h != ChargePump::Hold::Low && h != ChargePump::Hold::Fine) {
        return;   /* something else took the range */
    }
    s_wait.on = false;
    if (s_peek) {   /* unwatched here */
        s_peek = false;
        Acq::readAs(0u);
    }
    s_pkFirst = false;
    s_ampOnly = false;   /* a pin moves */
    const bool mid = h == ChargePump::Hold::Low, early = Acq::settling();
    tr('u', (uint8_t)((mid ? 1u : 2u) | (s_trWhy << 4)), s_soft.last());
    s_trWhy = 0u;   /* early: the shunt never came in, no recharge */
    leadEnd();
    const uint32_t now = micros(), since = now - s_softUs;
    if (Gates::fast()) {
        s_fast.up(mid, now);
        if (mid && s_parts.late(now)) {
            partsOld();
        }
    } else if (mid) {
        s_parts.trip(early, since, now);
    }
    const bool charge = !mid && s_midNew;   /* over MID's limit from the recharge of OUT+ on: no switch time in that */
    s_midNew = mid && (!early || rising());
    const uint16_t was = (uint16_t)(s_rcPairs >> 16), is = (uint16_t)s_rcPairs;
    s_rcLow = mid && !early && s_rcOk ? (was < is ? was : is) : (uint16_t)0u;
    s_rcUs  = now;
    (void)ChargePump::holdFine(mid ? ChargePump::Hold::Fine : ChargePump::Hold::Top);
    timeMark(mid ? 0u : 3u, mid ? s_upCode[0] : s_upCode[1]);
    if (!s_wHave && !charge) {
        s_wMark  = Acq::mark();
        s_wLimit = mid ? s_upCode[0] : s_upCode[1];
        s_wHave  = true;
    }
    s_soft.wentUp(mid);
    s_soft.enter(SoftRange::From::Other);
    s_ups  = s_ups + 1u;
    (void)Acq::watch(!mid ? kNoTrip : !s_midNew ? (uint16_t)s_upCode[1] : rawCode(Cal::Mid, wideNa(Cal::Mid)), softUp, softPair, softDue);
}

static_assert(CFG_VREF_UV == 2500000u && CFG_ADC_BITS == 16u, "rawCode scale");
static_assert(CFG_INA_REF_UV + CFG_FINE_LOW_WIDE_NA * (CFG_SHUNT_200R_NV_PER_UA / 1000000u) < CFG_VREF_UV - 100u, "LOW wide limit");
static_assert(CFG_INA_REF_UV + CFG_FINE_MID_WIDE_NA / (1000000u / CFG_SHUNT_2R_NV_PER_UA) < CFG_VREF_UV - 100u, "MID wide limit");

/* Raw code where the corrected current reaches the limit at this OUT+: the limit plus what the calibration takes off. */
uint16_t limitCode(Cal::Rng r, int32_t limitUa, uint32_t outMv)
{
    const int32_t na  = limitUa * 1000;
    const int32_t raw = 2 * na - Cal::current(r, na, outMv);
    return rawCode(r, raw > (int32_t)wideNa(r) ? (int32_t)wideNa(r) : raw);
}

int32_t limitUa(Cal::Rng r)
{
    const Settings::Data &d = Settings::get();
    if (r == Cal::Low) {
        const int32_t v = (int32_t)d.limLow * 10;
        return v < CFG_RLIM_LOW_MIN_UA || v > CFG_RLIM_LOW_MAX_UA ? CFG_FINE_LOW_UA : v;
    }
    return d.limMid < CFG_RLIM_MID_MIN_MA || d.limMid > CFG_RLIM_MID_MAX_MA ? CFG_FINE_MID_UA : (int32_t)d.limMid * 1000;
}

/* Load current that fits a range, uA: its limit, less where load + zero-load current pass full scale. */
int32_t fitUa(Cal::Rng r, uint32_t mv)
{
    const int32_t zeroUa = Fix::divS<1000u>(-Cal::current(r, 0, mv));
    const int32_t room   = (r == Cal::Low ? CFG_FINE_LOW_SUM_UA : CFG_FINE_MID_SUM_UA) - (zeroUa > 0 ? zeroUa : 0);
    const int32_t lim    = limitUa(r);
    return room < lim ? room : lim;
}

/* Code a load of ua gives in MID or HIGH at this OUT+ */
uint16_t signedCode(Cal::Rng r, int32_t ua, uint32_t mv)
{
    if (r == Cal::Mid) {
        return rawCode(Cal::Mid, 2 * ua * 1000 - Cal::current(Cal::Mid, ua * 1000, mv));
    }
    return pinCode(Fix::divS<1000u>((2 * ua - Cal::current(Cal::High, ua, mv)) * (int32_t)CFG_SHUNT_20MR_UV_PER_MA));   /* uA */
}

uint16_t loadCode(Cal::Rng r, int32_t ua, uint32_t mv) { return signedCode(r, ua > 0 ? ua : 0, mv); }

/* The window holds the even slots only, raw: 10 of its 25 follow an OUT+ sample and keep CARRY_1 of it (ChannelCarry.h). In HIGH that read
 * as 4 to 6 mA with nothing drawn: HIGH stayed for up to 60 s, and a fall changed 20 times [V] 26.1027. Codes, a mean */
uint16_t carried(uint16_t code, uint32_t mv)
{
    if (!CFG_ACQ_FIVE) {
        return code;
    }
    const int32_t v = (int32_t)Fix::div<1000u>(Fix::div<1000u>(mv * (CFG_DIV_LDO_VOLT_PPM / 1000u)) * 26214u);   /* OUT+ as a code: 65536 / 2500 mV */
    const int32_t c = (int32_t)code + Fix::divS<5u>(((v - (int32_t)code) * CFG_ACQ_CARRY_1 / 65536) * 2);
    return (uint16_t)(c < 1 ? 1 : c > 65535 ? 65535 : c);
}

/* The way out of range 'from' (MID, HIGH) into the next finer one */
SoftRange::Lim downLim(Cal::Rng from, uint32_t mv)
{
    const bool    mid  = from == Cal::Mid;
    const int32_t lim  = fitUa(mid ? Cal::Low : Cal::Mid, mv);
    /* A charge has just ended: its last current falls through LOW's limit, and as the 200 R comes in it runs over by 40 %. Lower, and
     * not on single samples */
    const bool    tail = mid && Setpoints::justCharged();
    const int32_t part = lim / 100 * (tail ? CFG_SOFT_QUICK_PCT : CFG_SOFT_FAST_PCT);
    const bool    mean = !mid && lim < 2 * CFG_SOFT_FAST_MID_UA - 4000;   /* under 36 mA two HIGH samples are too noisy */
    const int32_t off  = lim - (mid ? CFG_SOFT_FAST_LOW_UA : mean ? CFG_SOFT_FAST_MID_UA / 3 : CFG_SOFT_FAST_MID_UA);
    const int32_t qPart = lim / 100 * CFG_SOFT_QUICK_PCT, qOff = lim - CFG_SOFT_QUICK_LOW_UA;
    return {carried(loadCode(from, 0, mv), mv), carried(loadCode(from, part < off ? part : off, mv), mv),
            carried(loadCode(from, lim / 100 * (int32_t)(tail ? CFG_SOFT_TAIL_PCT : CFG_FINE_IN_PCT), mv), mv),
            tail ? (uint16_t)0u : carried(loadCode(from, qPart < qOff ? qPart : qOff, mv), mv),
            carried(signedCode(from, mid ? Cal::current(Cal::Low, -(int32_t)CFG_SOFT_FLOOR_LOW_NA, mv) / 1000
                                 : Cal::current(Cal::Mid, -(int32_t)CFG_SOFT_FLOOR_MID_NA, mv) / 1000, mv), mv), mean};
}

/* ---- a fixed LOW or MID over its end: the next amplifier is read, the pins stay (board/OverRange.h) ---- */
OverRange            s_over;
OverRange::Lim       s_overTo[2];   /* overTask() writes it with interrupts off */
volatile bool        s_overOn;
uint32_t             s_overMs;      /* over the leave current since */
bool                 s_overHot;
volatile uint32_t    s_overSeen;    /* ms, the last time a coarser amplifier was read */
volatile bool        s_overEver;
uint8_t              s_left;        /* 1 LOW, 2 MID: left for HIGH by itself */

/* MID's code over which LOW surely reads current that comes back */
uint16_t sureCode(uint32_t mv) { return carried(signedCode(Cal::Mid, Cal::current(Cal::Low, -(int32_t)CFG_BACK_SURE_NA, mv) / 1000, mv), mv); }

/* The window's DMA interrupt: two new current samples. */
constexpr uint16_t kOverEnd[2][2] = {{0u, 0u}, {rawCode(Cal::Low, -(int32_t)CFG_BACK_NA), rawCode(Cal::Mid, -(int32_t)CFG_FALL_FLOOR_NA)}};
void overPair(const uint16_t *w, uint8_t half)
{
    const bool     second = half == 1u, off = flowsBack();   /* the lower end counts only then */
    const uint16_t a = w[second ? 2 : 0], b = w[second ? 3 : 1], z = off && half != Acq::kAfterPause ? 1u : 0u;   /* code 0 is a reading then */
    /* nothing can flow at the leads: the fixed range at once, as in Auto (owner 12-26) */
    const bool     shut = !off && s_over.back && s_over.read != s_over.base && !Relay::k1Closed();
    if (shut) {
        s_over.start(s_over.base);
    }
    if (shut || s_over.step(a != 0u ? a : z, b != 0u ? b : z, s_overTo, kOverEnd[off ? 1 : 0])) {
        Acq::unwatch();
        Acq::readAs(s_over.read);
        s_overSeen = millis();
        s_overEver = true;
        (void)Acq::watch(kNoTrip, nullptr, overPair, nullptr);
    }
}

void overOff()
{
    if (s_overOn) {
        s_overOn = false;
        Acq::unwatch();
        Acq::readAs(0u);
    }
    s_overHot = false;
}

void overTask(uint8_t base, uint32_t mv)
{
    const SoftRange::Lim m = downLim(Cal::Mid, mv), h = downLim(Cal::High, mv);
    const uint16_t sure = sureCode(mv);
    uint32_t irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __disable_irq();
    s_overTo[0] = {m.slow, sure};
    s_overTo[1] = {h.slow, h.floor};
    if (!Acq::watching() || s_over.base != base) {   /* new, or the stream started again */
        Acq::unwatch();
        Acq::readAs(0u);
        s_overOn = false;
        if (!Acq::settling()) {
            s_over.start(base);
            s_overOn = Acq::watch(kNoTrip, nullptr, overPair, nullptr);
        }
    }
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
    if (s_over.read != s_over.base) {
        s_overSeen = millis();
    }
    uint32_t       ma    = 0u;
    const uint32_t leave = s_over.read == 2u && OutCurrent::ma(ma, CFG_FINE_STALE_MS) ? overLeaveMs(ma) : 0u;
    if (leave == 0u) {
        s_overHot = false;
    } else if (!s_overHot) {
        s_overHot = true;
        s_overMs  = millis();
    } else if (msSince(s_overMs) >= leave && !ChargePump::going()) {
        ChargePump::range(ChargePump::Range::High);
        s_left = (uint8_t)(base + 1u);
        Debug::printf("\r\n  range %s left for high: %lu mA\r\n", base == 0u ? "low" : "mid", (unsigned long)ma);
    }
}

void softOff()
{
    s_hiNeed = s_hiMean = 0u;
    if (ChargePump::heldFine()) {
        Acq::unwatch();
        leadEnd();
        ChargePump::releaseFine();
    }
    if (s_peek) {
        s_peek = false;
        Acq::unwatch();
        Acq::readAs(0u);
    }
}

/* Into a range: the pins and the trip together, no interrupt between. */
bool softEnter(Cal::Rng r, SoftRange::From from)
{
    static const ChargePump::Hold kHold[3] = {ChargePump::Hold::Low, ChargePump::Hold::Fine, ChargePump::Hold::Top};
    uint32_t irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __disable_irq();
    Acq::unwatch();
    s_wait.on = false;
    tr('d', (uint8_t)r, s_soft.last());
    if (s_peek) {
        s_peek = false;
        Acq::readAs(0u);
    }
    if (r == Cal::Low) {
        s_hiNeed = s_hiMean = 0u;   /* of this fall only */
    }
    s_ampOnly = false;   /* a pin moves. Left standing from a fall, the next LOW had no room for its swing: out again after 0.14 ms, and MID for
                          * 100 ms with nothing drawn, 4 to 15 V [V] 12-28 */
    bool           ok   = ChargePump::holdFine(kHold[r]);
    const bool     late = Acq::settling();
    const uint16_t lim  = r == Cal::High ? kNoTrip : late ? (uint16_t)s_lateCode[r] : r == Cal::Low ? (uint16_t)s_upCode[0]
                        : from == SoftRange::From::High ? (uint16_t)s_upCode[1] : rawCode(r, wideNa(r));
    ok = ok && Acq::watch(lim, softUp, softPair, softDue);
    s_soft.enter(from);
    s_softUs = micros();
    s_fast.down(r == Cal::Mid, s_softUs);
    s_parts.expect(0u, s_softUs);
    s_lead = false;   /* the wave goes on */
    s_riseMean = 0u;
    s_midNew = r == Cal::Mid && from == SoftRange::From::Other && !late;
    s_rcLow  = 0u;
    if (!ok) {
        softOff();
    }
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
    return ok;
}

/* LOW's trip now: full scale while its current still swings in, fast gates only */
uint16_t lowTrip() { return s_wide ? rawCode(Cal::Low, wideNa(Cal::Low)) : (uint16_t)s_upCode[0]; }

/* The gate is empty: the finer shunt carries the current, read it with its own limit. */
void softSettled()
{
    uint32_t irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __disable_irq();
    const ChargePump::Hold h = ChargePump::holdNow();
    if (Acq::settling() && Acq::gateOff() && (h == ChargePump::Hold::Low || h == ChargePump::Hold::Fine)) {
        if (s_pkFirst && h == ChargePump::Hold::Low) {   /* LOW swings to its lower end as it comes in after a fall, 0.3 ms [V] 26.1190: MID's amplifier reads that */
            s_pkFirst = false;
            tr('g', (uint8_t)h, 1u);
            s_soft.settled();
            s_fast.enter();
            s_parts.lowHeld();
            s_wide = false;
            peekOn();
            __asm volatile("csrw 0x800, %0" : : "r"(irq));
            return;
        }
        s_pkFirst = false;
        Acq::unwatch();
        Acq::rangeChanged();
        tr('g', (uint8_t)h, 0u);
        s_soft.settled();
        s_fast.enter();
        s_parts.lowHeld();
        s_wide   = Gates::fast() && h == ChargePump::Hold::Low && !s_ampOnly;   /* no pin moved: nothing swings in */
        s_ampOnly = false;
        s_wideUs = micros();
        s_midNew = h == ChargePump::Hold::Fine && rising();
        if (!Acq::watch(h == ChargePump::Hold::Low ? (s_peek ? (uint16_t)s_peekUp : lowTrip()) : s_midNew ? rawCode(Cal::Mid, wideNa(Cal::Mid)) : (uint16_t)s_upCode[1],
                        softUp, softPair, softDue)) {
            softOff();
        }
    }
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
}

constexpr uint16_t kBackCode = rawCode(Cal::Low, -(int32_t)CFG_BACK_NA);
constexpr uint16_t kWaitCode = rawCode(Cal::Low, CFG_MOVE_LOW_NA);
constexpr uint16_t kMidEnd   = rawCode(Cal::Mid, -(int32_t)CFG_FALL_FLOOR_NA);

/* MID to LOW. With fast gates and a load that stands still the set voltage starts its wave first, the pins follow
 * CFG_LIFT_LEAD_US later. true = the pins changed. */
bool goLow()
{
    uint16_t code;
    uint32_t ua = 0u;
    const bool fast = Gates::fast(), still = fast && (s_fast.steady(code) || s_riseMean != 0u);
    if (s_riseMean != 0u) {
        code = s_riseMean;
    }
    if (fast && !still && s_fast.settles(micros())) {
        return false;
    }
    if (still) {
        const int32_t v = (((int32_t)code - (int32_t)s_dn[0].zero) * 977 >> 10) + s_ownUa;   /* 0.954 uA a code */
        ua = v > 0 ? (uint32_t)v : 0u;
        if (!s_lead && Setpoints::lift(ua)) {
            s_lead   = true;
            s_leadUs = micros();
            return false;
        }
    }
    const bool load = s_riseMean == 0u;   /* after a rise it is the capacitor's charge and is gone at once: after some starts the guard named the wrong parts and MID stayed [V] 26.1216 */
    if (!softEnter(Cal::Low, SoftRange::From::Other)) {
        return false;
    }
    const int32_t out = (int32_t)ua - s_ownUa;   /* our own part shows in LOW with its bypass on too */
    if (load && out > (int32_t)CFG_PARTS_EMPTY_MIN_UA) {
        s_parts.expect(rawCode(Cal::Low, (s_ownUa + out / 2) * 1000), micros());
    }
    return true;
}

/* While the wave leads: true = nothing else to do with these samples */
bool leading(uint16_t a, uint16_t b)
{
    if (!s_lead) {
        return false;
    }
    if (a > s_lateCode[Cal::Low] || b > s_lateCode[Cal::Low]) {   /* 4 mA, as once the pins are over: the load, stay in MID */
        leadEnd();
        return true;
    }
    if (micros() - s_leadUs >= CFG_LIFT_LEAD_US && SlotLogic::changeMayGo(Spi2::inSlot()) && goLow()) {   /* no write out as the pins change */
        s_downs = s_downs + 1u;
    }
    return true;
}

/* Interrupt, pins in LOW: MID's amplifier from here. */
void peekOn()
{
    Acq::unwatch();
    Acq::readAs(1u);
    s_peek  = true;
    s_peekUs = micros();
    s_pkLow  = 0u;
    s_backRun = 0u;
    s_age   = 0u;
    tr('p', 1u, 0u);
    if (!Acq::watch(s_peekUp, softUp, softPair, softDue)) {
        softOff();
    }
}

/* Two new samples of MID's amplifier with the pins in LOW. */
void peekPair(const uint16_t *w, uint8_t half)
{
    if (half == Acq::kAfterPause) {
        return;
    }
    const uint16_t a = w[half != 0u ? 2 : 0], b = w[half != 0u ? 3 : 1];
    if (s_age < 2u) {
        return;
    }
    if (a < s_peekDn && b < s_peekDn) {   /* more comes back than LOW's limit: the 200 R would hold the fall up. The pins go up, the rule of a fall from there */
        if (++s_pkLow >= CFG_UNDER_HALVES) {
            s_pkLow    = 0u;
            s_move     = true;
            s_moveUp   = false;
            s_moveSlow = false;
            s_moveUs   = micros();
            s_moveTail = 0u;
            s_lowN     = 0u;
            s_back     = false;
            Acq::unwatch();
            s_trWhy = 6u;
            softUp();
        }
        return;
    }
    s_pkLow = 0u;
    /* The way in swings the current under LOW's end for 0.5 to 1.4 ms, up to 2.4 ms after the pins [V] m230. That is ours and no reason to leave
     * LOW. MID's amplifier reads through it, no sample is lost. Counted from the pins: counted from the decision it was over too early, and
     * LOW threw itself out 40 times a fall [V] m227 */
    if (micros() - s_peekUs >= CFG_BACK_SWING_US) {
        s_peek    = false;
        s_ampOnly = true;
        s_age     = 0u;
        Acq::unwatch();
        Acq::readAs(0u);
        tr('p', 0u, b);
        if (!Acq::watch(lowTrip(), softUp, softPair, softDue)) {   /* softSettled() makes the change with the next samples */
            softOff();
        }
    }
}

/* The window's DMA interrupt: two new current samples. One range down as soon as the load fits it. */
void softPair(const uint16_t *w, uint8_t half)
{
    const ChargePump::Hold h   = ChargePump::holdNow();
    const bool             mid = h == ChargePump::Hold::Fine;
    if (Setpoints::moving() != s_trMoves) {
        s_trMoves = !s_trMoves;
        tr('s', s_trMoves ? 1u : 0u, Setpoints::vsetCode());
    }
    if (Acq::settling() && Acq::gateOff()) {   /* the moment the gate is empty, not when the main loop comes by: 1 ms with two streams [V] 26.1044 */
        s_age = 0u;
        softSettled();
        return;
    }
    const uint16_t pa = w[half == 1u ? 2 : 0], pb = w[half == 1u ? 3 : 1];
    s_rcPairs = h != ChargePump::Hold::Low || s_peek || Acq::settling() ? 0u : pa != 0u && pb != 0u ? s_rcPairs << 16 | ((uint32_t)pa + pb) >> 1 : s_rcPairs;
    s_age = half == Acq::kAfterPause || Acq::settling() ? (uint8_t)0u : s_age < 255u ? (uint8_t)(s_age + 1u) : s_age;
    /* nothing can flow at the leads: no waiting for the capacitor, LOW at once (owner 12-26). Not while OUT+ still runs down inside the unit, as at
     * a start with charge left on it: the move ended here, HIGH's samples under zero counted as no load, and HIGH and MID took turns 12 times in
     * 38 ms [V] m223 */
    if (s_move && !s_moveUp && !Relay::k1Closed() && !flowsBack()) {
        s_move    = false;
        s_wait.on = false;
        s_back    = false;
    }
    if (s_wait.on && h == ChargePump::Hold::Low) {
        if (half == Acq::kAfterPause || !SlotLogic::changeMayGo(Spi2::inSlot())) {   /* a DAC write is out: the next samples, 2 us later */
            return;
        }
        const uint32_t now = micros();
        if (Setpoints::moving()) {
            s_moveUs = now;
        }
        switch (s_wait.sample(w[half != 0u ? 2 : 0], w[half != 0u ? 3 : 1], kWaitCode, Setpoints::moving() || now - s_moveUs < s_moveTail)) {
        case MoveWait::Go::Mid:
            s_moveUs = now;
            Acq::unwatch();
            s_trWhy = 5u;
            softUp();
            Setpoints::rangeTaken();
            break;
        case MoveWait::Go::Over:
            s_wait.on = false;
            s_move    = false;
            break;
        default: break;
        }
        return;
    }
    if (s_peek && h == ChargePump::Hold::Low) {
        peekPair(w, half);
        return;
    }
    if (h == ChargePump::Hold::Low && half != Acq::kAfterPause && !Acq::settling()) {   /* 'range log': how long LOW's amplifier stood at its end */
        if (w[half != 0u ? 2 : 0] < kBackCode && w[half != 0u ? 3 : 1] < kBackCode && s_age >= 1u) {
            s_endRun = s_endRun < 65535u ? (uint16_t)(s_endRun + 1u) : s_endRun;
        } else if (s_endRun != 0u) {
            tr('e', 0u, s_endRun);
            s_endRun = 0u;
        }
    }
    /* LOW at its lower end after a move and after its own swing, 80 us without a break: the current stays there. Up a range, and from
     * there the rule of a fall. The swing of LOW's own way in is not seen here: MID's amplifier is read through it (peekPair). The mean of 80 us
     * from 2.5 ms on threw LOW out 40 times a fall, a spike each [V] m227 */
    if (s_back && h == ChargePump::Hold::Low && half != Acq::kAfterPause && !Acq::settling()) {
        const bool     second = half != 0u;
        const uint16_t a = w[second ? 2 : 0], b = w[second ? 3 : 1];
        s_backRun = s_age >= 2u && a < kBackCode && b < kBackCode ? (uint8_t)(s_backRun + 1u) : (uint8_t)0u;
        if (s_backRun >= CFG_BACK_HALVES) {
            s_backRun = 0u;
            const uint32_t now = micros();
            s_back     = false;
            s_backN    = s_backN + 1u;
            s_backs    = s_backs + 1u;
            s_move     = true;
            s_moveUp   = false;   /* from here the rule of a fall: MID's mean says when LOW reads it */
            s_moveUs   = now;
            s_moveTail = 0u;
            Acq::unwatch();
            s_trWhy = 1u;
            softUp();
        }
        return;
    }
    const uint16_t na = w[half == 1u ? 2 : 0], nb = w[half == 1u ? 3 : 1];   /* the two new ones; na = 0: only one */
    /* Our own capacitor runs back, under what LOW or MID reads. One range up, and from there the rule of a fall, which looks at the
     * lower end too (owner 12-27). Everything else goes on as before. */
    if (!s_move && flowsBack() && half != Acq::kAfterPause && h != ChargePump::Hold::Top && !Acq::settling()) {
        const uint16_t end = mid ? kMidEnd : kBackCode;
        s_underN = na < end && nb < end ? (uint8_t)(s_underN + 1u) : (uint8_t)0u;
        if (s_underN != 0u) {
            s_fallUs = micros();
        }
        if (s_underN >= CFG_UNDER_HALVES) {
            s_underN   = 0u;
            s_move     = true;
            s_moveUp   = false;
            s_moveSlow = false;
            s_moveUs   = micros();
            s_moveTail = 0u;
            s_lowN     = 0u;
            s_backN    = s_fall ? 1u : 0u;   /* a fall of the set voltage: LOW only once MID's mean says it reads there, not by trying */
            Acq::unwatch();
            s_trWhy = 2u;
            softUp();
            return;
        }
    }
    if (h == ChargePump::Hold::Low && Gates::fast() && !Acq::settling() && s_parts.empty(nb, micros())) {
        partsOld();
    }
    if ((!mid && h != ChargePump::Hold::Top) || !s_dnOk || Acq::settling()) {
        return;
    }
    if (mid && leading(na, nb)) {
        return;
    }
    /* a load over the finer range: 1.2 x LOW's limit in MID, for the noise. In HIGH what keeps it there */
    const SoftRange::Lim &sl = s_dn[mid ? 0 : 1];
    const uint16_t part = (uint16_t)Fix::div<3u>((uint32_t)(sl.slow - sl.zero));   /* every 2.5 us: as a plain / it was 4 % of the core */
    const uint16_t big = mid ? (uint16_t)(sl.slow + (part > CFG_FAST_OVER_CODES ? part : CFG_FAST_OVER_CODES)) : sl.slow;
    const bool     may = Gates::fast() ? s_fast.may(mid, na, nb, big, micros()) : !mid || !s_parts.stay(na, nb, big, micros());
    if (s_parts.holdsMid() && Settings::newParts()) {   /* the kicks prove the parts that are set: the old waits were a mistake */
        s_fast = FastRange();
        s_parts.reset();
        s_parts.sure();
        Gates::g_fast = true;
        return;
    }
    if (mid && s_midNew) {
        const uint16_t a = w[half == 1u ? 2 : 0], b = w[half == 1u ? 3 : 1], lim = s_upCode[1];
        if (!RangeTrip::forcedOrHigh()) {
            return;   /* tripped already: its interrupt comes next */
        }
        if (b == 0u) {
            return;   /* not filled yet. Taken for a sample under the limit it ended the recharge: the next one at 32 mA went to HIGH, 100 to 200 mA [V] 12-29 */
        }
        /* While the output rises its own capacitor takes 12 to 36 mA: MID reads 58, the trip stands there (owner 12-26: no HIGH
         * for it). A load over the limit goes up as the rise is over. */
        if (!rising()) {
            if (b > lim) {
                /* The known recharge off it: only what is over the limit then is a load (owner 12-29). MID reads first 9 us behind the pins at the least */
                const uint32_t us = micros() - s_rcUs;
                if (a != 0u && SoftRange::loadOver(a, b, lim) && b > lim + Recharge::codes(s_rcLow, us > 9u ? us - 9u : 0u)) {
                    Acq::unwatch();
                    softUp();
                }
                return;
            }
            s_rcLow  = 0u;
            s_midNew = false;   /* recharged far enough: the trip has the normal limit from here */
            Acq::watchLimit(lim);
        }
    }
    const SoftRange::Lim &l = s_dn[mid ? 0 : 1];   /* fineTask() writes it with interrupts off */
    if (s_move) {
        if (half == Acq::kAfterPause) {
            return;
        }
        const uint32_t now = micros();
        if (Setpoints::moving()) {
            s_moveUs = now;
        } else if (!mid && s_moveUp && s_riseBack) {
            s_move = false;   /* the voltage is there and the load took it back to HIGH: load pulses went H M H every 0.7 ms for good, 20 changes in 10 ms [V] 12-29 */
            return;
        }
        if (mid && !s_moveUp) {   /* more comes back than MID can read: on in HIGH */
            constexpr uint16_t f = rawCode(Cal::Mid, -(int32_t)CFG_FALL_FLOOR_NA);
            s_lowN = w[half != 0u ? 2 : 0] < f && w[half != 0u ? 3 : 1] < f ? s_lowN + 1u : 0u;
            if (s_lowN >= CFG_FALL_FLOOR_HALVES) {
                s_lowN     = 0u;
                s_hiNeed   = s_hiMean != 0u ? (uint16_t)(s_hiMean + CFG_FALL_AGAIN_CODES) : (uint16_t)0u;
                s_moveSlow = false;
                Acq::unwatch();
                s_trWhy = 3u;
                softUp();
                return;
            }
        }
        /* After a fall the 47 uF gives back more than LOW reads for 0.07 to 0.6 s, going down slowly. One mean of 0.26 ms is off by some uA, the first
         * lucky one let LOW in too early and it was thrown out until the current really fitted: 40 changes, a spike each [V] m227 to m232.
         * So the mean of 4 ms decides, against -10 uA: LOW comes once */
        const bool            again = mid && !s_moveUp;
        /* HIGH's zero is off by up to 1.5 mA in a fall: MID was tried 10 times in 4 ms, at its lower end each time, a spike each, 11.8 to 11 V [V] 12-28.
         * A try that failed says how far: the next one on a mean of 0.5 ms, that much higher */
        const bool            more  = !mid && !s_moveUp && s_hiNeed != 0u;
        SoftRange::Lim        lr    = l;
        if (mid && s_moveUp) {   /* after a rise it is the capacitor's last current, only falling: nothing to bounce, so nearly the limit itself */
            lr.slow = s_riseCode;
        }
        const SoftRange::Held d     = s_soft.held(w, half != 0u, lr, Setpoints::moving() || now - s_moveUs < s_moveTail, again || more, more ? s_hiNeed : (uint16_t)s_sure,
                                                      more ? CFG_FALL_AGAIN_LONG : CFG_BACK_LONG);
        if (s_soft.windows() - s_trWin >= 8u || d != SoftRange::Held::Stay) {
            s_trWin = s_soft.windows();
            tr('w', (uint8_t)((uint8_t)d | (mid ? 16u : 0u) | (again ? 32u : 0u)), s_soft.last());
        }
        if (d == SoftRange::Held::Down) {
            s_hiMean = mid ? (uint16_t)0u : s_soft.last();
            s_riseBack = !mid && s_moveUp;
            s_move   = !mid;   /* in LOW: the move is over */
            s_back   = mid && s_backN < CFG_BACK_MAX;   /* after a rise too: ON at 1 V with the capacitor still full of 13 V, LOW stood at its end for 0.35 s [V] 26.1215 */
            s_backUs = now;
            s_riseMean = mid && s_moveUp ? s_soft.last() : (uint16_t)0u;
            s_pkFirst  = mid && !s_moveUp;
            if (mid ? goLow() : softEnter(Cal::Mid, SoftRange::From::High)) {
                s_downs = s_downs + 1u;
            }
        } else if (d == SoftRange::Held::Free && now - s_moveUs >= (mid && s_moveUp ? CFG_RISE_LAST_US : CFG_MOVE_TAIL_US)) {   /* OUT+ follows with 3.3 ms: its charge is still over the limit. At 15 V its last current falls for 0.1 s: given up after 4 ms, LOW came 35 ms late [V] 26.1188 */
            s_move = false;
        }
        return;
    }
    if (!may) {
        return;
    }
    if (s_soft.windows() != s_trWin) {
        s_trWin = s_soft.windows();
        tr('w', (uint8_t)(3u | (mid ? 16u : 0u)), s_soft.last());
    }
    if ((half == Acq::kAfterPause ? s_soft.afterPause(w[0], w[1], mid, l) : s_soft.step(w, half != 0u, mid, l)) &&
        (mid ? goLow() : softEnter(Cal::Mid, SoftRange::From::High))) {
        timeMark(1u, l.fast);
        s_downs = s_downs + 1u;
    }
}

/* A DAC write waits for this sample's way down. */
bool softDue(uint16_t code)
{
    const ChargePump::Hold h = ChargePump::holdNow();
    const bool           mid = h == ChargePump::Hold::Fine;
    return (mid || h == ChargePump::Hold::Top) && s_dnOk && !s_move && !Gates::fast() && !Acq::settling() && code < s_dn[mid ? 0 : 1].fast;
}

/* Interrupts off. Up to the range of the move: MID while the output rises (the charge of the 47 uF is mA), HIGH while it
 * falls (the 47 uF gives mA back, and only HIGH reads that far under zero). A small fall is slow and stays in MID. Before the first DAC write the 200 R carries
 * next to nothing: changed later, the drop over it goes into the 47 uF at once, 36 mA for 0.1 ms [V] 26.395. */
void moveRange()
{
    if (!s_moveUp && (!Relay::k1Closed() || Relay::holding())) {
        return;   /* softPair() ends the move: LOW */
    }
    if (ChargePump::holdNow() == ChargePump::Hold::Low) {
        Acq::unwatch();
        s_trWhy = 4u;
        softUp();
    }
    if (!s_moveUp && !s_moveSlow && ChargePump::holdNow() == ChargePump::Hold::Fine) {
        Acq::unwatch();
        s_trWhy = 4u;
        softUp();
    }
    if (s_moveUp && !s_midNew && ChargePump::holdNow() == ChargePump::Hold::Fine && !Acq::settling()) {
        s_midNew = true;
        Acq::watchLimit(rawCode(Cal::Mid, wideNa(Cal::Mid)));
    }
}

/* The range switches are in use: the output on, just off, or coming on (what the zero calibration left on OUT+ drains then, in HIGH or MID for 50 ms) */
bool driven() { return SourceEnable::cosOn() || Relay::offTail() || Relay::holding() || OutputSeq::state() != OutputSeq::St::Off; }

/* Keeps the limits on OUT+ and starts or stops the software range. No range is decided here. */
void fineTask()
{
    uint32_t mv = 0u;
    const ChargePump::Range set = ChargePump::rangeNow();
    if (!s_hEnabled || !Ovp::outMv(mv, CFG_FINE_STALE_MS) || !RangeTrip::ok() || !driven() ||
        !ChargePump::pumpOn() || set != ChargePump::Range::Auto || !Acq::running() ||
        !Cal::zeroKnown(Cal::Low) || !Cal::zeroKnown(Cal::Mid) || !Cal::zeroKnown(Cal::High)) {
        s_dnOk = false;
        softOff();
        s_parts.reset();
        if (!s_moveUp) {   /* the fall after OFF is over: nothing of it into the next start */
            s_move = false;
            s_back = false;
        }
        if ((set == ChargePump::Range::Low || set == ChargePump::Range::Mid) && ChargePump::pumpOn() && Acq::running() && RangeTrip::ok() &&
            driven() && Ovp::outMv(mv, CFG_FINE_STALE_MS)) {
            overTask(set == ChargePump::Range::Low ? 0u : 1u, mv);
        } else {
            overOff();
        }
        return;
    }
    s_overOn   = false;   /* range() took its watch away */
    s_overEver = false;
    s_overHot = false;
    const SoftRange::Lim fromMid = downLim(Cal::Mid, mv), fromHigh = downLim(Cal::High, mv);
    const uint16_t sure = sureCode(mv);
    const uint16_t upLow = limitCode(Cal::Low, fitUa(Cal::Low, mv), mv), upMid = limitCode(Cal::Mid, fitUa(Cal::Mid, mv), mv);
    const uint16_t pkUp = limitCode(Cal::Mid, fitUa(Cal::Low, mv), mv), pkDn = signedCode(Cal::Mid, -fitUa(Cal::Low, mv), mv);
    const bool     fast    = Gates::fast();
    const uint16_t lateLow = loadCode(Cal::Mid, fast ? CFG_FAST_KICK_UA : fitUa(Cal::Low, mv) + CFG_SETTLE_LOW_UA, mv);
    const int32_t  own     = -Cal::current(Cal::Low, 0, mv) / 1000;
    const uint16_t lateMid = loadCode(Cal::High, fitUa(Cal::Mid, mv) + CFG_SETTLE_MID_UA, mv);
    const int32_t  risePart = fitUa(Cal::Low, mv) / 100 * (int32_t)CFG_SOFT_RISE_PCT, riseRoom = CFG_FINE_LOW_SUM_UA - CFG_SOFT_RISE_SWING_UA - own;
    const uint16_t rise = carried(loadCode(Cal::Mid, risePart < riseRoom ? risePart : riseRoom, mv), mv);
    uint32_t       irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __disable_irq();   /* one set of limits for the interrupts */
    s_dn[0]     = fromMid;
    s_sure  = sure;
    s_riseCode  = rise;
    s_dn[1]     = fromHigh;
    s_upCode[0] = upLow;
    s_upCode[1] = upMid;
    s_peekUp    = pkUp;
    s_peekDn    = pkDn;
    s_lateCode[Cal::Low] = lateLow;
    s_lateCode[Cal::Mid] = lateMid;
    s_ownUa     = own > 0 ? own : 0;
    s_dnOk      = true;
    s_rcOk      = mv >= 3000u;
    s_wide      = s_wide && fast && usSince(s_wideUs) < CFG_FAST_WIDE_US;
    const ChargePump::Hold h = ChargePump::holdNow();
    if (h == ChargePump::Hold::Low) {
        Acq::watchLimit(Acq::settling() ? lateLow : s_peek ? pkUp : lowTrip());
    } else if (h == ChargePump::Hold::Fine && !s_midNew) {
        Acq::watchLimit(Acq::settling() ? lateMid : upMid);
    }
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
    if (ChargePump::heldFine()) {
        softSettled();
        return;
    }
    const bool wasMid = s_hHeld, wasHigh = s_gHeld;   /* start in the range the board is in */
    if (!softEnter((Cal::Rng)OutCurrent::range(), SoftRange::From::Other)) {
        return;
    }
    if (Setpoints::moving() && Setpoints::rising()) {   /* the output came on with a rise under way */
        __asm volatile("csrr %0, 0x800" : "=r"(irq));
        __disable_irq();
        s_moveUp = Setpoints::rising();
        s_moveSlow = Setpoints::slowFall();
        s_lowN   = 0u;
        s_moveUs = micros();
        s_moveTail = CFG_MOVE_TAIL_US;
        s_back   = false;
        s_backN  = 0u;
        s_move   = true;
        moveRange();
        __asm volatile("csrw 0x800, %0" : : "r"(irq));
    }
    if (wasMid) {
        hReleased(Why::ToFine);   /* a chatter hold is over: its pins are taken */
    }
    if (wasHigh) {
        s_gHeld   = false;
        s_gStep   = false;
        s_gWhyOff = Why::ToFine;
        s_gGen++;
        gRearm();
    }
}

/* The way back from the switch to the first sample over the limit, in the ring */
uint32_t firstOver(uint32_t f0, uint8_t ch, uint16_t limit, bool down)
{
    uint32_t first = f0;
    for (uint32_t k = 0u; k < CFG_RTIME_BACK && Acq::channelAt(first - 2u) == ch && Acq::codeAt(first - 2u) != 0u &&
                          (Acq::codeAt(first - 2u) > limit) != down; k++) {
        first -= 2u;
    }
    return first;
}

/* Every switch up: how long it took, the worst kept */
void worstTask()
{
    if (!s_wHave || (int32_t)(Acq::doneTo() - (s_wMark.frame + 2u)) < 0) {
        return;
    }
    const uint32_t f0 = s_wMark.frame & ~1u, first = firstOver(f0, Acq::channelAt(f0 - 4u), s_wLimit, false);
    if (first != f0 && f0 - first < 2u * CFG_RTIME_BACK) {
        const uint32_t ns = (s_wMark.frame - first) * (1000000000u / CFG_ACQ_SPS) + s_wMark.cnt * (1000000000u / CFG_ACQ_TIM_HZ);
        s_worstNs = ns > s_worstNs ? ns : s_worstNs;
    }
    s_wHave = false;
}

/* 'range time': samples around the change, oldest first. Times are frames of 1.25 us from the frame the change came in. */
PA_COLD void timeShow()
{
    const bool     down  = s_tBy == 1u;
    const uint32_t f0    = s_tMark.frame & ~1u;
    const uint8_t  ch    = Acq::channelAt(f0 - 4u);
    const uint32_t first = firstOver(f0, ch, s_tLimit, down);
    Debug::printf("  range time: %s, IN%u, limit %u, frame +%lu counts, first %ld, DAC %ld, pause %lu\r\n  ",
                  down ? "down" : s_tBy == 2u ? "HIGH_CMP" : "up", (unsigned)ch, (unsigned)s_tLimit,
                  (unsigned long)s_tMark.cnt, (long)(int32_t)(first - s_tMark.frame),
                  (long)(int32_t)(s_tMark.resume - s_tMark.frame), (unsigned long)s_tMark.pause);
    for (uint32_t f = f0 - first > CFG_RTIME_SHOWN ? f0 - CFG_RTIME_SHOWN : first - 6u; f != f0 + 2u * CFG_RTIME_AFTER; f += 2u) {
        Debug::printf("%ld:%u/%u ", (long)(int32_t)(f - s_tMark.frame), (unsigned)Acq::codeAt(f), (unsigned)Acq::channelAt(f));
    }
    Debug::printf("\r\n");
    s_tHave = false;
}

void timeTask()
{
    if (!s_tHave || (int32_t)(Acq::doneTo() - (s_tMark.frame + 2u * CFG_RTIME_AFTER)) < 0) {
        return;
    }
    timeShow();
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

PA_COLD void partsSay()
{
    s_partsWrong = false;
    Debug::print("\r\n  range parts: set new, but the old ones are fitted. Old waits used\r\n");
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
    Setpoints::vsetRaw(s_swCode);   /* ramped there first */
    s_swUs = micros();
    s_sw   = Sw::Up;
    Debug::printf("  sweep codes %u -> %u -> %u, %lu us per code, %lu ms each way\r\n", (unsigned)s_swFrom,
                  (unsigned)s_swTo, (unsigned)s_swFrom, (unsigned long)us,
                  (unsigned long)((uint32_t)(s_swTo - s_swFrom) * us / 1000u));
}

}  // namespace

/* console 'sweep' */
PA_COLD static void sweepStep()
{
    if (!SourceEnable::cosOn() || Setpoints::vsetTargetCode() != s_swCode) {
        s_sw = Sw::Off;   /* LDO off or someone else set VSET: give up the setpoint */
        Debug::printf("  sweep aborted at code %u\r\n", (unsigned)s_swCode);
        return;
    }
    if (Setpoints::vsetCode() != s_swCode || usSince(s_swUs) < s_swPeriod) {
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

static bool outLeft();

void RangeCmp::task()
{
    ChargePump::task();
    if (s_partsWrong) {
        partsSay();
    }
    gTask();   /* first: MID_CMP chatter takes a mid hold straight to high */
    fineTask();
    timeTask();
    worstTask();
    hTask();
    if (s_fall && !outLeft()) {
        s_fall = false;
    }
    if (s_sw == Sw::Off) {
        return;
    }
    sweepStep();
}

extern "C" void EXTI7_0_IRQHandler(void) PA_IRQ;
extern "C" void EXTI7_0_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kEdge);
    const uint32_t f = EXTI->INTFR & (kHighLine | kMidLine);
    EXTI->INTFR = f;
    if (f & kMidLine) {
        if (!digitalRead(PIN_MID_CMP) && ChargePump::held()) {
            s_hIsrRel = true;
            ChargePump::releaseHoldIsr();   /* load wants HIGH: the comparators take over now */
        }
    }
    if (f & kHighLine) {
        if (!digitalRead(PIN_HIGH_CMP) && !ChargePump::heldFine()) {
            timeMark(2u, rawCode(Cal::Low, CFG_FINE_LOW_UA * 1000u));   /* the comparators switch */
        }
        const uint32_t i = s_hiIdx;
        s_hiUs[i] = micros();
        s_hiMs    = millis();
        s_hiIdx   = (i + 1u == CFG_HOLD_EDGES) ? 0u : i + 1u;
        s_edges[0] = s_edges[0] + 1u;
        push(0u, (uint8_t)(digitalRead(PIN_HIGH_CMP) != 0));
    }
    if (f & kMidLine) {
        const uint32_t i = s_moIdx;
        s_moUs[i] = micros();
        s_moMs    = millis();
        s_moIdx   = (i + 1u == CFG_HOLD_EDGES) ? 0u : i + 1u;
        s_edges[1] = s_edges[1] + 1u;
        push(1u, (uint8_t)(digitalRead(PIN_MID_CMP) != 0));
    }
    Acq::rangeChanged();   /* S12: the stream follows the comparators at once */
}

bool RangeCmp::highCmp() { return digitalRead(PIN_HIGH_CMP) != 0; }
bool RangeCmp::midCmp() { return digitalRead(PIN_MID_CMP) != 0; }

/* OUT+ has something to give back. At 0 V LOW stands at its lower end by the amplifier's own offset, and a start from there counted as a fall: 13 changes [V] 26.1187 */
static bool outLeft()
{
    uint32_t mv;
    return Ovp::outMv(mv, CFG_FALL_LEFT_AGE_MS) && mv > CFG_FALL_LEFT_MV;
}

void RangeCmp::moveStart(bool up, bool slow, bool more)
{
    s_lead = false;   /* it was about to go to LOW: Setpoints has ended the wave */
    s_riseMean = 0u;
    tr('m', (uint8_t)((up ? 1u : 0u) | (slow ? 2u : 0u) | (more ? 4u : 0u) | ((uint8_t)ChargePump::holdNow() << 4)), Setpoints::vsetCode());
    if (more && s_move && s_moveUp == up) {   /* the next step of a sequence or battery: what the move found out stays */
        s_moveUs   = micros();
        s_moveTail = CFG_MOVE_TAIL_US;
        return;
    }
    s_moveUp = up;
    s_riseBack = false;
    s_moveSlow = slow;
    s_lowN   = 0u;
    s_hiNeed = s_hiMean = 0u;
    s_moveUs = micros();
    s_moveTail = more ? CFG_MOVE_TAIL_US : 0u;   /* the samples say when LOW fits, no wait on top (owner 12-26) */
    s_back   = false;
    s_backN  = 0u;
    s_wait.on = false;
    /* A fall takes no range by itself (owner 12-26): the measured current decides, at its lower end too while flowsBack(). */
    s_fallUs = s_moveUs;
    s_fall   = !up && outLeft();   /* also with the relay open: ON for 1 V with OUT+ still at 3.5 V gave 57 ms LOW could not read [V] 26.1186 */
    s_move   = up && ChargePump::heldFine() && s_dnOk;
    if (s_move) {
        if (!more && (up || slow) && ChargePump::heldLow() && !Acq::settling()) {
            s_wait.start(up);   /* softPair() makes the change */
        } else {
            moveRange();
        }
    }
}

bool RangeCmp::moveWaits() { return s_wait.on && ChargePump::heldLow(); }

void RangeCmp::moveNow()
{
    if (moveWaits()) {
        moveRange();
    }
}

/* The setting, at the start and on a change. With the output on it waits for the next start. */
PA_COLD void RangeCmp::partsUse(bool fast)
{
    if (driven() || Gates::fast() == fast) {
        return;
    }
    uint32_t irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __disable_irq();
    Gates::g_fast = fast;
    s_fast        = FastRange();
    s_parts       = PartsGuard();
    ChargePump::park();
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
}

PA_COLD const char *RangeCmp::parts(bool fast)
{
    if (driven() || Relay::k1Closed()) {
        return "output on";
    }
    if (!Settings::setNewParts(fast)) {
        return "busy";
    }
    partsUse(fast);
    return nullptr;
}

PA_COLD void RangeCmp::partsReport()
{
    static const char *const kSay[3] = {"", ", but the old ones are fitted: old waits used", ", but the new ones are fitted: LOW is not used"};
    Debug::printf("  range parts: %s\r\n", Settings::newParts() ? "new (R108 4.7 k, R107 220 R)" : "old (R108 470 k, R107 220 k)");
    if (const uint8_t s = partsState()) {
        Debug::printf("  set %s%s\r\n", Settings::newParts() ? "new" : "old", kSay[s]);
    }
}

PA_COLD uint8_t RangeCmp::partsState() { return s_parts.holdsMid() ? 2u : Gates::fast() != Settings::newParts() ? 1u : 0u; }

uint8_t RangeCmp::over() { return s_overOn && s_overEver && msSince(s_overSeen) < CFG_OVER_SHOW_MS ? 1u : 0u; }
uint8_t RangeCmp::left() { return s_left; }
void RangeCmp::leftClear() { s_left = 0u; }

PA_COLD uint32_t RangeCmp::limitNow(bool low) { return low ? (uint32_t)limitUa(Cal::Low) : (uint32_t)limitUa(Cal::Mid) / 1000u; }
PA_COLD uint32_t RangeCmp::worstNs() { return s_worstNs; }

PA_COLD void RangeCmp::timeNext(bool down, bool high)
{
    s_tHave = false;
    s_tArm  = down ? kTimeDown : high ? kTimeHigh : kTimeUp;
    Debug::printf("  waiting for the next change %s\r\n", down ? "down" : high ? "to high" : "up");
}

PA_COLD bool RangeCmp::limit(bool low, uint32_t v)
{
    const uint32_t lo = low ? CFG_RLIM_LOW_MIN_UA : CFG_RLIM_MID_MIN_MA, hi = low ? CFG_RLIM_LOW_MAX_UA : CFG_RLIM_MID_MAX_MA;
    if (v < lo || v > hi) {
        Debug::printf("  %s %lu..%lu %s\r\n", low ? "low" : "mid", (unsigned long)lo, (unsigned long)hi, low ? "uA" : "mA");
        return false;
    }
    const Settings::Data &d = Settings::get();
    if (!Settings::setRange(low ? (uint8_t)(v / 10u) : d.limLow, low ? d.limMid : (uint8_t)v)) {
        Debug::print("  busy\r\n");
        return false;
    }
    return true;
}

PA_COLD void RangeCmp::traceReport(bool clear)
{
    if (clear) {
        s_trShown = 0u;
        s_trN     = 0u;
        Debug::print("  range log: on\r\n");
        return;
    }
    const uint32_t n = s_trN;
    Debug::printf("  range log %lu of %lu:", (unsigned long)s_trShown, (unsigned long)n);
    for (uint32_t k = 0u; k < CFG_RANGE_TRACE_PRINT && s_trShown < n; k++, s_trShown++) {
        const Tr &t = s_tr[s_trShown];
        Debug::printf(" %lu%c%u,%u", (unsigned long)t.us, (char)t.kind, (unsigned)t.aux, (unsigned)t.code);
    }
    Debug::print("\r\n");
}

PA_COLD void RangeCmp::extendReport()
{
    uint32_t mv = 0u;
    Ovp::outMv(mv, CFG_IOUT_MAX_AGE_MS);
    const char *state = !RangeTrip::ok() ? "off, trip test failed"
                      : !Cal::zeroKnown(Cal::Mid) ? "waits for 'cal step zl'"
                      : !Acq::running() ? "waits for 'acq start'"
                      : !ChargePump::heldFine() ? "ready" : ChargePump::heldLow() ? "low" : ChargePump::holdNow() == ChargePump::Hold::Fine ? "mid" : "high";
    Debug::printf("  move %u up %u, set moves %u, new %u, back %lu/%lu, settling %u, hold %u, ok %u, last %u, sure %u, rise %u | MID %u %u %u %u | HIGH %u %u %u %u\r\n", s_move, s_moveUp,
                  Setpoints::moving(), s_midNew, (unsigned long)s_backs, (unsigned long)s_backN, Acq::settling(), (unsigned)ChargePump::holdNow(), s_dnOk,
                  s_soft.last(), (unsigned)s_sure, (unsigned)s_riseCode, s_dn[0].zero, s_dn[0].fast, s_dn[0].slow, s_dn[0].floor, s_dn[1].zero, s_dn[1].fast, s_dn[1].slow, s_dn[1].floor);
    Debug::printf("  software range: %s | OUT+ %lu mV | %lu up, %lu down\r\n", state, (unsigned long)mv,
                  (unsigned long)s_ups, (unsigned long)s_downs);
    for (uint8_t k = 0u; k < 2u; k++) {
        const Cal::Rng  r = k == 0u ? Cal::Low : Cal::Mid;
        Debug::printf("  %s: up to %ld uA\r\n", k == 0u ? "low" : "mid", (long)fitUa(r, mv));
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
    {"sweep", "sweep <from V> <to V> [us/code] | stop", cmdSweep},
};
const uint8_t RangeCmp::kCmdCount = (uint8_t)(sizeof(RangeCmp::cmds) / sizeof(RangeCmp::cmds[0]));
