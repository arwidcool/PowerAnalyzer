#include "pa_irq.h"
#include "board/ChannelCarry.h"
#include "board/Acq.h"
#include "board/DacSlot.h"
#include "board/Gates.h"
#include "board/Eth.h"
#include "board/Usb.h"
#include "board/SlotLogic.h"

#include <stdlib.h>
#include <string.h>

#include "board/ChargePump.h"
#include "board/PassMeter.h"
#include "board/RangeCmp.h"
#include "board/RangeTrip.h"
#include "board/SamplePairs.h"
#include "board/SampleStep.h"
#include "board/SlotOrder.h"
#include "board/Spi2.h"
#include "system/Arduino_h417.h"
#include "system/DbgUart_h417.h"
#include "system/Debug.h"
#include "system/Dma2_h417.h"
#include "system/Dma_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"

#include "board/SourceEnable.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_faults.h"
#include "fixmath.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

/* ---------------------------------------------------------------- constants, all from board_config.h */

constexpr uint32_t kN    = CFG_ACQ_RING;
constexpr uint32_t kMask = kN - 1u;
constexpr uint8_t  kTx   = CFG_DMA_ACQ_TX_CH;
constexpr uint8_t  kRx   = CFG_DMA_ACQ_RX_CH;
constexpr uint8_t  kTrip = CFG_DMA2_TRIP_CH;
constexpr uint32_t kPair = 2u * CFG_ACQ_PERIOD_CNT;   /* a current frame and the one after it */
static_assert(CFG_DMA2_TRIP_CH == 5u, "handler name follows the channel");

static_assert((kN & kMask) == 0u && kN <= 65535u, "ring: a power of 2 the DMA counter can hold");
static_assert(CFG_ACQ_TIM_HZ % CFG_ACQ_SPS == 0u, "sample period is not a whole number of timer counts");
static_assert(CFG_ACQ_FILL_AHEAD <= kN / 4u && CFG_ACQ_FILL_NEAR < CFG_ACQ_FILL_AHEAD && CFG_ACQ_FILL_GUARD < CFG_ACQ_FILL_AHEAD, "fill window");
static_assert((CFG_ACQ_EPOCHS & (CFG_ACQ_EPOCHS - 1u)) == 0u && (CFG_ACQ_RESUMES & (CFG_ACQ_RESUMES - 1u)) == 0u,
              "queues: powers of 2");
static_assert(CFG_ACQ_RESUMES * (CFG_VSET_RAMP_TICK_US * (CFG_ACQ_SPS / 1000u) / 1000u - CFG_ACQ_PAUSE_LONG) >= kN, "pauses of a ramp: the ring overruns before their queue");
static_assert(CFG_DMA_ACQ_TX_CH == 7u && CFG_DMA_ACQ_RX_CH == 8u, "handler names follow the channels");
static_assert(CFG_ACQ_LOG_MAX < kN / 2u, "log snapshot inside the ring");

/* SPI2 BR with HSRXEN on: SCK = HCLK / (BR + 2), the smallest BR at or under the limit (RM 23.4.1 BR table). */
constexpr uint16_t brFor(uint32_t hz, uint16_t br = 0u)
{
    return (br < 7u && CFG_HCLK_HZ / (br + 2u) > hz) ? brFor(hz, (uint16_t)(br + 1u)) : br;
}
constexpr uint16_t kBr        = brFor(CFG_ACQ_SCK_MAX_HZ);
constexpr uint32_t kSckHz     = CFG_HCLK_HZ / (kBr + 2u);
constexpr uint32_t kFrameCnt  = CFG_ACQ_FRAME_BITS * (kBr + 2u) * (CFG_ACQ_TIM_HZ / CFG_HCLK_HZ);   /* timer counts per frame: 32 at 100 MHz, 64 at 200 MHz */
static_assert(kSckHz <= CFG_ACQ_SCK_MAX_HZ, "acq SCK over its limit");
static_assert(CFG_ACQ_TIM_HZ % CFG_HCLK_HZ == 0u, "whole timer counts per SCK");
static_assert(CFG_ACQ_PERIOD_CNT <= 65536u, "TIM9 period");
static_assert(CFG_ACQ_REQ_CNT + CFG_ACQ_DMA_LAT_CNT + kFrameCnt + CFG_ACQ_QUIET_CNT <= CFG_ACQ_PERIOD_CNT,
              "the 16-bit frame does not fit in one sample period at this SCK");
constexpr uint32_t kFrameNs = 1000000000u / CFG_ACQ_SPS;   /* 1250 */

/* CFG word as clocked: 14 bits MSB first in a 16-bit frame (TPC51701 CFG, S5 notes). RB = 1: no read-back. */
constexpr uint16_t wordFor(uint8_t ch)
{
    return (uint16_t)(((CFG_ADC_CFG_BASE & ~1u) | CFG_ACQ_CFG_RB | ((uint32_t)ch << CFG_ADC_CH_SHIFT)) << 2);
}
inline uint8_t chOf(uint16_t word) { return (uint8_t)((word >> (2u + CFG_ADC_CH_SHIFT)) & 7u); }

/* Current per channel: nA = (pin uV - INA_REF) x 1e6 / (pin nV per uA). Exact integer forms, checked here. */
static_assert(CFG_SHUNT_200R_NV_PER_UA % 1000000u == 0u, "IN0: uV divides");
static_assert(1000000u % CFG_SHUNT_2R_NV_PER_UA == 0u && 1000000u % CFG_SHUNT_20MR_NV_PER_UA == 0u, "IN1, IN2: uV multiplies");
static_assert(CFG_ADC_CH_SHUNT_200R == 0u && CFG_ADC_CH_SHUNT_2R == 1u && CFG_ADC_CH_SHUNT_20MR == 2u, "current channels 0..2");

/* TIM9 output compare modes for CH3 (CHCTLR2 OC3M, bits 6:4, RM 15.4) */
constexpr uint16_t kOcPwm1   = TIM_OCMode_PWM1 | TIM_OCPreload_Enable;          /* CNV high while CNT < CH3CVR */
constexpr uint16_t kOcForceH = TIM_ForcedAction_Active | TIM_OCPreload_Enable;   /* CNV held high */
constexpr uint16_t kSmsExtClk1 = TIM_SMS_0 | TIM_SMS_1 | TIM_SMS_2;                /* external clock mode 1 */

PA_COLD_DATA const char *const kNet[CFG_ADC_CHANNELS] = {"INA_IN_HIGH", "INA_IN_MID", "INA_IN_LOW", "LDO_VOLT",
                                            "PSU_VMON",    "GND",        "GND",        "GND"};

/* ---------------------------------------------------------------- state */

#if CFG_ACQ_TUNE
/* Bench trial of the frame timing, HCLK counts: period, CNV high, request, SPI BR ('acq tune', used from the next start) */
uint16_t s_tune[4] = {(uint16_t)CFG_ACQ_PERIOD_CNT, (uint16_t)CFG_ACQ_CNV_HIGH_CNT, (uint16_t)CFG_ACQ_REQ_CNT, kBr};
#define ACQ_T(i, fixed) ((uint32_t)s_tune[i])
#else
#define ACQ_T(i, fixed) (fixed)
#endif

enum class St : uint8_t { Off, Wait, Probe, Run, PauseReq, Paused, Stopping };
PA_COLD_DATA const char *const kStName[] = {"off", "starting", "lag probe", "running", "pausing", "DAC write", "stopping"};

enum : uint8_t { kValid = 0u, kDrop = 1u, kBlank = 2u };   /* sample state in the flag ring, bits 5:4 */

struct Stat {
    uint32_t n;
    uint16_t ref, mn, mx;
    int64_t  sum;    /* of code - ref */
    uint64_t sum2;   /* of (code - ref)^2 */
};

struct Epoch {
    uint32_t        frame;   /* conversions from this frame on use the range */
    RangeCmp::Range range;
};

/* DMA rings in DTCM (MEMORY_MAP rule 3); index = frame number mod CFG_ACQ_RING */
uint16_t s_acqRx[kN] __attribute__((aligned(4)));
uint16_t s_acqTx[kN] __attribute__((aligned(4)));
alignas(4) uint8_t s_acqFlags[kN];       /* per frame: channel bits 2:0, state bits 5:4 */
uint16_t s_acqLog[CFG_ACQ_LOG_MAX];      /* 'log' snapshot: codes ... */
uint8_t  s_logFl[CFG_ACQ_LOG_MAX];       /* ... and their flags */
/* Hot on purpose: its callers are PA_COLD, so the compiler put it in flash too, and 2048 frames took 19 ms: the ring
 * overran at every guard trip (26.556). */
PA_HOT __attribute__((noinline)) void logKeep(uint32_t from, uint32_t n, uint32_t stride)
{
    for (uint32_t k = 0u; k < n; k++, from += stride) {
        s_acqLog[k] = s_acqRx[from & kMask];
        s_logFl[k]  = s_acqFlags[from & kMask];
    }
}

volatile St       s_state;
St                s_pauseFrom;
bool              s_stopReq;
bool              s_cosSeen;
uint32_t          s_startMs;
uint32_t          s_stopUs;
volatile uint32_t s_txHalves;            /* TX DMA half-rings done (HT and TC interrupts) */
volatile uint8_t  s_dmaErr;

/* plan (producer) */
SlotOrder::Plan   s_fill;                /* TX ring planned up to frame s_fill.to */
volatile uint16_t s_wordI;
uint16_t          s_wordV;
volatile uint8_t  s_iCh;
RangeCmp::Range   s_range;
bool              s_plan;                /* the plan is in the TX ring (Run and its pauses) */
Epoch             s_ep[CFG_ACQ_EPOCHS];
volatile uint32_t s_epHead;
uint32_t          s_epTail;
Epoch             s_epCur;
bool              s_epSettle;            /* s_epCur is inside its settle frames. Cleared once passed, for the same reason */
uint32_t          s_epFull;

/* pauses for the DAC */
bool          s_slotUse = CFG_SLOT_USE != 0u;
volatile bool s_shifted;    /* a word was lost or came twice: every sample after it has the wrong channel */
volatile bool s_slotWait;   /* a DAC write waits for a period it can start in */
SlotLogic::Sure  s_sure;    /* the reader goes no further than what is known to be in its place */
SlotLogic::Slips s_slotSlips;
SlotLogic::Late  s_late;
SlotLogic::Note  s_note;    /* taken when the samples are found moved */
uint32_t          s_pauseP0;
uint32_t          s_pauseUs;
volatile uint32_t s_pauses;
volatile uint32_t s_pausedPeriods;
uint32_t          s_res[CFG_ACQ_RESUMES];   /* first frame after each pause */
uint8_t s_resLen[CFG_ACQ_RESUMES];      /* periods each pause took */
uint32_t          s_moreAt, s_moreLen;    /* rest of a pause that goes into samples not read yet */
volatile uint32_t s_resHead;
uint32_t          s_resTail;
uint32_t          s_resFull;
volatile uint32_t s_lastResume;
uint32_t          s_phaseBad;   /* starts after a pause that were not in step with TIM9 */
uint32_t          s_pumpPhase = CFG_ACQ_NS_CNT(CFG_PUMP_PHASE_NS);

/* probe */
uint32_t          s_probeAt;
uint8_t           s_lag = CFG_ACQ_LAG;
bool              s_lagMeasured;

/* reader */
uint32_t          s_rd;                  /* next frame to read */
uint32_t          s_validFrom;
bool              s_validWait;           /* frames before s_validFrom still come. Once passed it is not compared again: 2^31 frames on it reads as ahead (26.199) */
Stat              s_stat[CFG_ADC_CHANNELS];
int64_t           s_curSumNa;
uint32_t          s_curN;
uint32_t          s_drops, s_blanks, s_overruns, s_slips, s_gapPeriods, s_aux, s_served, s_timeouts;
bool              s_faulted;             /* FAULT_ACQ raised once per start */
uint32_t          s_runId;               /* S16: +1 every start, so the USB stream sees a new run */
uint32_t          s_contFrom;            /* S16: first frame of the unbroken stretch the reader processed */

/* window for 'acq stats' */
uint32_t          s_winUs, s_winPeriods, s_winFrames, s_winPauses, s_winPaused, s_winGaps;
/* 'acq noise': block means of the current channel, every sample, one block length per output rate */
struct Block {
    int32_t  acc;
    uint32_t k, n;    /* samples in the open block, blocks done */
    int64_t  sum;     /* of the block sums, each from s_nzRef */
    uint64_t sum2;
};
constexpr uint16_t kNzLen[] = CFG_ACQ_NOISE_LEN;
constexpr uint8_t  kNzN     = (uint8_t)(sizeof(kNzLen) / sizeof(kNzLen[0]));
Block             s_nz[kNzN];
uint32_t          s_nzMs, s_nzT0;        /* window length, 0 = off */
uint16_t          s_nzRef;
uint8_t           s_nzCh = CFG_ADC_CHANNELS;   /* channel of the blocks, CFG_ADC_CHANNELS = none yet */
/* gap check */
uint32_t          s_gcMs, s_gcP, s_gcF, s_gcPa, s_gcN;

/* one single read served from the stream */
struct Req {
    bool             active;
    bool             auxPlaced;
    uint8_t          ch;
    Adc51701::DoneFn done;
    void            *ctx;
    uint32_t         after;   /* a sample converted after the request: frame >= this */
    uint32_t         auxAt;
    uint32_t         t0;
} s_req;

/* F20 range trip: every current sample goes ring -> DMA2 ch5 -> TIM1 CH4CVR, which drives MCU_OVERWRITE_MOS */
volatile bool     s_wOn;
volatile bool     s_parkWait;  /* a DAC write waits for a range change that is due (TIM10 CH1 ends the wait) */
uint32_t          s_wFirst;    /* after a DAC pause: the first current sample that counts ... */
bool              s_wSecond;   /* ... TIM10 CH1 fires again for the one after it */
uint32_t          s_wNew;      /* the first frame that can hold the range set last */
uint32_t          s_lastPause; /* periods without a frame in the last DAC pause */
uint32_t          s_pauseMax, s_pauseLong;   /* the longest one, and how many over CFG_ACQ_PAUSE_LONG */
uint32_t          s_frameOff;   /* frame number less period number since the last start */
uint8_t           s_stopTry;   /* tries of this DAC write's pause */
bool              s_stopDue;   /* the frames end, their end is not handled yet */
bool              s_pauseNow;  /* this DAC write has waited once: no second wait */
bool (*s_wDue)(uint16_t);      /* this sample asks for a range down */
volatile bool     s_wBlank;   /* the limit waits for the first samples of the new range, or after a DAC pause */
volatile uint16_t s_wLimit;
void (*s_wOver)();
void (*s_wPair)(const uint16_t *w, uint8_t);   /* the window's next 2 samples are in */
alignas(4) volatile uint16_t s_window[4];   /* software auto-range: the last 4 current samples */
constexpr uint8_t kWindow = CFG_DMA2_WINDOW_CH;

/* OUT+ for the OVP window: the highest level two neighbouring samples both reached since takeOut() */
uint16_t s_outPrev, s_outHi, s_outLast;
uint32_t s_outN;

/* log streaming */
uint32_t s_logN, s_logPos, s_logStep = 1u, s_tripN;

/* ---------------------------------------------------------------- small helpers */

struct Crit {
    uint32_t g;
    Crit()
    {
        __asm volatile("csrr %0, 0x800" : "=r"(g));
        __disable_irq();
    }
    ~Crit() { __asm volatile("csrw 0x800, %0" : : "r"(g)); }
};

inline bool before(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }

inline uint32_t txPos() { return (kN - Dma::ch(kTx)->CNTR) & kMask; }
inline uint32_t rxPos() { return (kN - Dma::ch(kRx)->CNTR) & kMask; }

/* Frames sent so far. Call with interrupts off. The HT/TC count gives the half-ring, the counter the rest; valid
 * while the interrupt is at most half a ring late (10 ms). */
uint32_t txAbsLocked()
{
    const uint32_t base = s_txHalves * (kN / 2u);
    return base + ((txPos() - base) & kMask);
}

/* Frames received: the TX count less the frame in flight. d > 1 = the RX DMA lost a word (slip). */
uint32_t rxAbsLocked(uint32_t &d)
{
    const uint32_t tp = txPos();
    const uint32_t rp = rxPos();
    d                 = (tp - rp) & kMask;
    /* one read of the TX position for both: read again, a frame that starts in between puts the result on a sample not in yet.
     * Its place still holds the last lap's: with five frames in a row that is often another channel. CC mode took a current
     * for OUT+ that way and kicked the limit [V] 12-23. */
    const uint32_t base = s_txHalves * (kN / 2u);
    return base + ((tp - base) & kMask) - d;
}

void muxSet(uint8_t ch, uint32_t field)
{
    /* DMAMUX field = request - 1 (SDK DMA_MuxChannelConfig); DMA1 ch n = mux index n - 1, 7 bits per byte */
    const uint32_t idx = (uint32_t)ch - 1u;
    const uint32_t sh  = (idx & 3u) * 8u;
    Crit           c;
    if (idx < 4u) {
        DMAMUX->CFGR0_3 = (DMAMUX->CFGR0_3 & ~(0x7Fu << sh)) | ((field & 0x7Fu) << sh);
    } else {
        DMAMUX->CFGR4_7 = (DMAMUX->CFGR4_7 & ~(0x7Fu << sh)) | ((field & 0x7Fu) << sh);
    }
}

uint32_t muxGet(uint8_t ch)
{
    const uint32_t idx = (uint32_t)ch - 1u;
    const uint32_t sh  = (idx & 3u) * 8u;
    return (((idx < 4u) ? DMAMUX->CFGR0_3 : DMAMUX->CFGR4_7) >> sh) & 0x7Fu;
}

inline void cnvHigh() { TIM9->CHCTLR2 = (uint16_t)((TIM9->CHCTLR2 & ~TIM_OC3M) | kOcForceH); }
/* The frame requests come from TIM4, on TIM9's clock and in step with it: CC1 = the CNV fall. A DAC pause stops TIM4
 * between two requests, so no request is cut off half way: only early in a period. */
inline bool earlyInPeriod() { return TIM9->CNT_32 + CFG_ACQ_REQ_GUARD_CNT < CFG_ACQ_REQ_CNT; }
inline void framesOff() { TIM4->CTLR1 = 0u; }
inline void framesOn()
{
    TIM4->CNT_32 = TIM9->CNT_32;   /* a few counts late: the write time, inside the CNV margin */
    TIM4->CTLR1  = TIM_CEN;
}
inline void cnvRun() { TIM9->CHCTLR2 = (uint16_t)((TIM9->CHCTLR2 & ~TIM_OC3M) | kOcPwm1); }

/* 16-bit frames, mode 0, the acquisition SCK; stale RX word and OVR cleared (read DATAR then STATR). SPE off for
 * the change (RM SPI CTLR1). Both DMA enables stay on: Spi2's channels are off while the bus is lent. */
void spiAcqMode()
{
    SPI2->CTLR1 &= ~SPI_CTLR1_SPE;
    SPI2->HSCR  = SPI_HSCR_HSRXEN;   /* late SDO sampling, and the BR table HCLK / (BR + 2) (RM 23.4.10) */
    SPI2->CTLR1 = (uint16_t)((SPI2->CTLR1 & ~(SPI_CTLR1_CPOL | SPI_CTLR1_CPHA | SPI_CTLR1_BR)) | SPI_CTLR1_DFF |
                             (uint16_t)(ACQ_T(3, kBr) << 3));
    (void)SPI2->DATAR;
    (void)SPI2->STATR;
    SPI2->CTLR1 |= SPI_CTLR1_SPE;
}

volatile uint32_t       s_idle[2];              /* stays 0; two, so one request never ends the transfer */
uint32_t                s_tripLate;             /* rounds that began with a request left over */
uint32_t                s_tripEarly;            /* ... and ran ahead of the samples all the same: begun again */

/* No more copies: only the asking timer stops. The channel itself stays on: copyStart() sets it up again, idle. */
void copyStop()
{
    TIM12->CTLR1 = 0u;
}

/* Copies from the next current sample on, to the end of the ring; the transfer-complete interrupt starts the next
 * round 2.5 us before its first sample. Only while frames run. */
void copyStart()
{
    Crit c;
    copyStop();
    TIM12->DMAINTENR = 0u;   /* withdraws a request that waits */
    /* TIM12 ran on after the last copy: over 2.5 us later it has asked once more. That request waits for the channel and
     * would copy the first entry before its sample is in, and so the whole round one pair early: 20 ms old samples
     * (a voltage code there tripped to HIGH, 6 times in 5 records [V] 12-23). An idle word takes it. */
    Dma2::go(kTrip, s_idle, 2u);
    const uint32_t cnt = TIM9->CNT_32;
    const uint32_t tx  = txPos();
    const uint32_t rx  = rxPos();
    const SampleStep::Plan p = SampleStep::plan(cnt, rx, tx != rx, CFG_ACQ_PERIOD_CNT,
                                                CFG_ACQ_REQ_CNT + CFG_ACQ_NS_CNT(CFG_ACQ_SENT_NS), CFG_ACQ_NS_CNT(CFG_TRIP_ARM_NS));
    const uint32_t at = p.frame & kMask;
    s_tripLate += Dma2::ch(kTrip)->CNTR != 2u ? 1u : 0u;
    Dma2::go(kTrip, &s_acqRx[at], (uint16_t)((kN - at) / 2u));
    TIM12->INTFR     = 0u;
    TIM12->DMAINTENR = TIM_CC1DE | TIM_CC2DE;
    uint32_t gone = TIM9->CNT_32 + CFG_ACQ_PERIOD_CNT - cnt;   /* counts spent here: well under one period */
    gone          = gone >= CFG_ACQ_PERIOD_CNT ? gone - CFG_ACQ_PERIOD_CNT : gone;
    const uint32_t at0 = kPair - 1u - (p.wait > kPair - 1u ? kPair - 1u : p.wait) + gone;
    TIM12->CNT_32 = at0 > kPair - 2u ? kPair - 2u : at0;   /* late: the copy runs now, its sample is in */
    TIM12->CTLR1  = TIM_CEN;
}

/* An empty window: the range changed, or samples are missing. 0 = not filled: the sample register reads 0 until the
 * first new sample. Its DMA channel runs for good and is never stopped here. */
void windowStart()
{
    s_window[0] = s_window[1] = s_window[2] = s_window[3] = 0u;
}

bool s_wAfter;   /* this blank follows a DAC pause */

/* The limit counts once 'frames' more frames are in: TIM10 CH1 fires then (it counts frame periods). Until then the pin
 * is forced: a full-scale sample of the range just left trips at any limit (HW-26 26.51). */
void blankFor(uint32_t frames)
{
    s_wBlank = true;
    RangeTrip::force(true);
    RangeTrip::clearSample();
    TIM10->CH1CVR_32 = TIM10->CNT_32 + frames;
    TIM10->INTFR     = (uint16_t)~TIM_CC1IF;
}

void watchEnd(bool over)
{
    const bool was = s_wOn;
    s_wOn = false;
    if (was) {
        copyStop();
        if (over && s_wOver) {
            s_wOver();
        }
    }
}

RangeCmp::Range s_readAs = RangeCmp::Range::Low;   /* a fixed range over its end: this coarser amplifier is read (board/OverRange.h) */

RangeCmp::Range pinRange()
{
    if (!ChargePump::pumpOn()) {
        return RangeCmp::Range::Low;   /* no gate drive: both bypass FETs off */
    }
    switch (ChargePump::rangeNow()) {
    case ChargePump::Range::High: return RangeCmp::Range::High;
    case ChargePump::Range::Mid:  return RangeCmp::Range::Mid;
    case ChargePump::Range::Low:  return RangeCmp::Range::Low;
    default:                      break;
    }
    switch (ChargePump::holdNow()) {
    case ChargePump::Hold::Mid:
    case ChargePump::Hold::Fine:
    case ChargePump::Hold::Step: return RangeCmp::Range::Mid;
    case ChargePump::Hold::Top:
    case ChargePump::Hold::High: return RangeCmp::Range::High;
    case ChargePump::Hold::Low:  return RangeCmp::Range::Low;
    default:                     break;
    }
    return RangeCmp::decided();
}

/* The range the stream reads: that of the pins, or a coarser one */
RangeCmp::Range physRange()
{
    const RangeCmp::Range r = pinRange();
    return ChargePump::pumpOn() && r < s_readAs ? s_readAs : r;
}

RangeCmp::Range   s_aim;     /* the range the pins ask for; s_range is the one read */
volatile uint32_t s_aimUs;

uint8_t chFor(RangeCmp::Range r)
{
    return r == RangeCmp::Range::Low ? CFG_ADC_CH_SHUNT_200R
         : r == RangeCmp::Range::Mid ? CFG_ADC_CH_SHUNT_2R
                                     : CFG_ADC_CH_SHUNT_20MR;
}

inline uint32_t uvOfCode(uint16_t code) { return (uint32_t)(((uint64_t)code * CFG_VREF_UV) >> CFG_ADC_BITS); }

/* Output current of one sample, nA. 32-bit for IN0 and IN1, one 64-bit multiply for IN2. */
int64_t naOf(uint8_t ch, uint16_t code)
{
    const int32_t d = (int32_t)uvOfCode(code) - (int32_t)CFG_INA_REF_UV;
    switch (ch) {
    case 0u: return (int64_t)(d / (int32_t)(CFG_SHUNT_200R_NV_PER_UA / 1000000u));
    case 1u: return (int64_t)(d * (int32_t)(1000000u / CFG_SHUNT_2R_NV_PER_UA));
    default: return (int64_t)d * (int64_t)(1000000u / CFG_SHUNT_20MR_NV_PER_UA);
    }
}

void raiseOnce(uint16_t kind)
{
    if (!s_faulted) {
        s_faulted = true;
        Fault::raise(FAULT_ACQ, kind, faultRuntimeSeverity(FAULT_ACQ));
    }
}

/* ---------------------------------------------------------------- plan (TX ring) */

/* Plan the TX ring from the fill frontier to CFG_ACQ_FILL_AHEAD ahead, 'most' frames at most (SlotOrder.h).
 * Interrupts off: the frame the DMA sends next cannot move past the guard while this runs. */
void fillLocked(uint32_t tx, uint32_t most) { SlotOrder::fill(s_acqTx, s_fill, tx, most, s_wordI, s_wordV); }

bool      s_auxEven;
Acq::Sum s_step[4];   /* since takeStep() */
constexpr Acq::Ends kNoEnds = {0xFFFFu, 0u};
Acq::Ends s_ends[4] = {kNoEnds, kNoEnds, kNoEnds, kNoEnds};   /* ... the lowest and highest code of them */
Acq::Sum s_charge[4];   /* the same samples since takeCharge(), less those still in s_step ... */
Acq::Sum s_chargeAt[4]; /* ... of which these were taken already */
bool planned(uint8_t ch) { return ch == CFG_ADC_CH_LDO_VOLT || ch == s_iCh; }

/* ---------------------------------------------------------------- hardware start and stop */

void dmaRing(uint8_t n, uint32_t request, bool toPeriph, volatile void *mem, uint32_t prio, uint32_t irqBits)
{
    DMA_Channel_TypeDef *c = Dma::ch(n);
    c->CFGR &= ~DMA_CFGR1_EN;
    DMA_InitTypeDef d;
    DMA_StructInit(&d);
    d.DMA_PeripheralBaseAddr = (uint32_t)(uintptr_t)&SPI2->DATAR;
    d.DMA_Memory0BaseAddr    = (uint32_t)(uintptr_t)mem;
    d.DMA_DIR                = toPeriph ? DMA_DIR_PeripheralDST : DMA_DIR_PeripheralSRC;
    d.DMA_BufferSize         = kN;
    d.DMA_PeripheralInc      = DMA_PeripheralInc_Disable;
    d.DMA_MemoryInc          = DMA_MemoryInc_Enable;
    d.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
    d.DMA_MemoryDataSize     = DMA_MemoryDataSize_HalfWord;
    d.DMA_Mode               = DMA_Mode_Circular;
    d.DMA_Priority           = prio;
    d.DMA_M2M                = DMA_M2M_Disable;
    DMA_Init(c, &d);
    muxSet(n, request - 1u);
    DMA1->INTFCR = Dma::all(n);
    c->CFGR |= irqBits;
}

void resetCounters()
{
    s_txHalves = 0u;
    s_dmaErr   = 0u;
    s_rd       = 0u;
    s_fill.to  = s_fill.base = 0u;
    s_plan     = false;
    s_epHead = s_epTail = 0u;
    s_resHead = s_resTail = s_moreLen = 0u;
    s_epFull = s_resFull = 0u;
    s_lastResume  = 0u;
    s_pauses      = 0u;
    s_pauseMax    = 0u;
    s_pauseLong   = 0u;
    s_phaseBad    = 0u;
    s_pausedPeriods = 0u;
    s_drops = s_blanks = s_overruns = s_slips = s_gapPeriods = s_aux = s_served = s_timeouts = 0u;
    s_curSumNa = 0;
    s_curN     = 0u;
    s_faulted  = false;
    s_stopReq  = false;
    s_shifted  = false;   /* one seen as the last run ended is not this run's */
    memset(s_stat, 0, sizeof(s_stat));
}

/* The pump timer on the same clock as TIM9, two frames per pump period: even frames (current) always at s_pumpPhase.
 * Set once at the start; the two timers never drift. */
void lockPump()
{
    Crit           c;
    const uint32_t a = TIM9->CNT_32;
    uint32_t       p = TIM10->CNT_32;
    const uint32_t b = TIM9->CNT_32;
    if (b < a) {
        p = TIM10->CNT_32;   /* a new period began between the two */
    }
    ChargePump::align(b + (p & 1u) * CFG_ACQ_PERIOD_CNT + s_pumpPhase);
}

void windowReset()
{
    Crit c;
    s_winUs      = micros();
    s_winPeriods = TIM10->CNT_32;
    s_winFrames  = txAbsLocked();
    s_winPauses  = s_pauses;
    s_winPaused  = s_pausedPeriods;
    s_winGaps    = s_gapPeriods;
    memset(s_stat, 0, sizeof(s_stat));
}

void probePlace(uint32_t at)
{
    s_acqTx[s_probeAt & kMask] = wordFor(CFG_ADC_CH_GND);
    s_probeAt                  = at;
    s_acqTx[at & kMask]        = wordFor(CFG_ADC_CH_PSU);
}

void hwStart()
{
    resetCounters();
    s_runId++;          /* S16 */
    s_contFrom = 0u;    /* S16 */
    for (uint32_t i = 0u; i < kN; i++) {
        s_acqTx[i] = wordFor(CFG_ADC_CH_GND);   /* lag probe: GND everywhere ... */
    }
    s_probeAt = CFG_ACQ_PROBE_AT;
    s_acqTx[s_probeAt] = wordFor(CFG_ADC_CH_PSU);   /* ... but one IN4 */
    s_wordV = wordFor(CFG_ADC_CH_LDO_VOLT);

    spiAcqMode();
    dmaRing(kRx, CFG_DMAREQ_SPI2_RX, false, s_acqRx, DMA_Priority_VeryHigh, DMA_CFGR1_TEIE);
    dmaRing(kTx, CFG_DMAREQ_TIM4_CH1, true, s_acqTx, DMA_Priority_High, DMA_CFGR1_HTIE | DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);
    Dma::ch(kRx)->CFGR |= DMA_CFGR1_EN;
    Dma::ch(kTx)->CFGR |= DMA_CFGR1_EN;

    /* TIM9: period 1.25 us, CH3 PWM1 on CNV. Loaded with CNV forced high, then the pin goes to the timer. */
    TIM9->CTLR1     = 0u;
    TIM9->DMAINTENR = 0u;
    TIM10->CTLR1    = 0u;
    TIM9->PSC       = 0u;
    TIM9->ATRLR_32  = ACQ_T(0, CFG_ACQ_PERIOD_CNT) - 1u;
    TIM9->CH3CVR_32 = ACQ_T(1, CFG_ACQ_CNV_HIGH_CNT);
    TIM9->CHCTLR2   = kOcForceH;
    TIM9->CCER      = TIM_CC3E;                  /* active high */
    TIM9->CTLR2     = TIM_MMS_1;                 /* TRGO = update: TIM10 counts periods */
    TIM9->CTLR1     = TIM_ARPE;
    TIM9->SWEVGR    = TIM_UG;                    /* PSC, ATRLR, CH3CVR loaded now */
    TIM9->CNT_32    = 0u;
    pinAlternate(PIN_ADC_CONVERSION, CFG_TIM9_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);   /* CNV stays high */

    TIM10->PSC      = 0u;
    TIM10->ATRLR_32 = 0xFFFFFFFFu;
    TIM10->CNT_32   = 0u;
    TIM10->SMCFGR   = TIM_TS_ITR3 | kSmsExtClk1;   /* TIM10 ITR3 = TIM9 TRGO (RM Table 15-2) */
    TIM10->CTLR1    = TIM_CEN;

    cnvRun();
    TIM4->CTLR1     = 0u;
    TIM4->PSC       = 0u;
    TIM4->ATRLR_32  = ACQ_T(0, CFG_ACQ_PERIOD_CNT) - 1u;
    TIM4->CH1CVR_32 = ACQ_T(2, CFG_ACQ_REQ_CNT);
    TIM4->SWEVGR    = TIM_UG;
    TIM4->INTFR     = 0u;                        /* write 0 clears: no stale request */
    TIM4->DMAINTENR = TIM_CC1DE;                 /* CC1 (CNV fall) starts each frame */
    TIM9->INTFR     = 0u;
    TIM9->CTLR1     = TIM_ARPE | TIM_CEN;
    framesOn();
    lockPump();
    windowReset();
    s_gcMs = millis();
    s_gcP = s_gcF = s_gcPa = s_gcN = 0u;
}

/* The DAC's way to the bus: between two frames, or by a pause. From flash and long: the bus is claimed for it instead of
 * holding the interrupts back. A write meanwhile is refused and comes again with the next ramp tick or pass. */
void slotSet(bool on)
{
    const bool mine = Spi2::claim();
    if (!mine && on) {
        return;   /* a write runs: next pass */
    }
    on ? DacSlot::begin() : DacSlot::end();
    if (on) {
        Crit     c;
        uint32_t d;
        s_sure.begin(rxAbsLocked(d), DacSlot::stats().writes);
    }
    if (mine) {
        Spi2::release();
    }
}

/* Everything back for Adc51701 single reads and Spi2. spi = false while Spi2 owns the bus (a DAC write runs). */
void teardown(bool spi)
{
    framesOff();   /* first: a request is never taken back while it can fire */
    watchEnd(true);     /* F20: no samples, no hold */
    copyStop();
    TIM9->DMAINTENR = 0u;
    TIM9->CTLR1     = 0u;
    TIM4->DMAINTENR = 0u;
    TIM10->CTLR1    = 0u;
    Dma::stop(kTx);
    Dma::stop(kRx);
    muxSet(kTx, CFG_DMAMUX_PARK);
    muxSet(kRx, CFG_DMAMUX_PARK);
    if (DacSlot::on()) {
        {
            Crit c;   /* a write ending in between would free the bus with this one still parked */
            s_slotWait = false;
            DacSlot::halt();
            Spi2::slotBack();
        }
        slotSet(false);
    }
    digitalWrite(PIN_ADC_CONVERSION, HIGH);   /* idle high, then back to a GPIO (chip select for single reads) */
    pinMode(PIN_ADC_CONVERSION, OUTPUT);
    if (spi) {
        SPI2->CTLR1 &= ~SPI_CTLR1_SPE;
        SPI2->CTLR1 &= ~SPI_CTLR1_DFF;
        SPI2->HSCR   = 0u;   /* Spi2's BR table again */
        (void)SPI2->DATAR;
        (void)SPI2->STATR;
    }
    s_plan     = false;
    s_state    = St::Off;
    s_parkWait = false;   /* TIM10 is off: left set, the next run paused for a DAC write that was gone (26.49) */
    s_wSecond  = false;
    s_wAfter   = false;
    Adc51701::rearm();
    if (s_req.active) {
        s_req.active          = false;
        Adc51701::DoneFn done = s_req.done;
        if (done) {
            done(false, s_req.ch, 0u, s_req.ctx);
        }
    }
    Spi2::unlend();   /* a parked DAC write goes now */
}

void beginStop()
{
    watchEnd(true);
    Crit c;
    framesOff();            /* CNV runs on: the frame in flight reads right, teardown() holds it high */
    TIM9->DMAINTENR = 0u;   /* no pause interrupt */
    s_state  = St::Stopping;
    s_stopUs = micros();
}

void abortWith(uint16_t kind, const char *why)
{
    raiseOnce(kind);
    Debug::printf("\r\n  ACQ STOP: %s\r\n", why);
    St st;
    {
        Crit c;
        st = s_state;
        framesOff();   /* teardown() takes the request off once all is still */
        TIM9->DMAINTENR = 0u;
        cnvHigh();
        s_state = St::Stopping;   /* a DAC write parked from here on goes out in Spi2::unlend() */
    }
    teardown(st != St::Paused);
}

/* ---------------------------------------------------------------- DAC pause (interrupt side) */

void onDacDone();

#if CFG_ACQ_PAUSE_STEPS
/* Counts from the period that lost its frame first: interrupt in, DAC frame started, DAC interrupt in, frames asked for. */
uint32_t s_pt[4], s_ptMax[4];
inline void step(uint8_t k)
{
    const uint32_t p = TIM10->CNT_32, c = TIM9->CNT_32;
    s_pt[k]    = (TIM10->CNT_32 - s_pauseP0) * CFG_ACQ_PERIOD_CNT + (TIM10->CNT_32 == p ? c : TIM9->CNT_32);
    s_ptMax[k] = s_pt[k] > s_ptMax[k] ? s_pt[k] : s_ptMax[k];
}
#else
inline void step(uint8_t) {}
#endif

/* Spi2 parked a DAC write. The update interrupt stops new frames, then holds CNV high once the frame in flight is
 * done. Never CNV high here: a frame reads from CNV fall to about 1050 ns, and CNV high puts SDO in high
 * impedance, so that frame would read zeros (F28 12-15: one code-0 sample per DAC write). */
void pauseStart()
{
    const St st = s_state;
    s_parkWait  = false;
    if (st != St::Probe && st != St::Run) {
        return;   /* stopping: Spi2::unlend() sends it. Paused (frames not back yet): the update interrupt sends it */
    }
    s_stopDue   = false;
    s_stopTry   = 0u;
    s_pauseFrom = st;
    s_pauseUs   = micros();
    s_state     = St::PauseReq;   /* the trip stays armed until the frames stop */
    TIM9->INTFR     = (uint16_t)~TIM_UIF;
    TIM9->DMAINTENR = TIM_UIE;
}

/* The newest current sample asks for another range: a pause now would hold that back by 10 us. */
bool changeDue()
{
    if (!s_wOn || s_wBlank) {
        return false;
    }
    uint32_t       d;
    const uint16_t code = s_acqRx[(rxAbsLocked(d) - 1u) & kMask & ~1u];
    return code > s_wLimit || (s_wDue && s_wDue(code));
}

/* watch() starts the pause with the new range, TIM10 CH1 at the latest. */
void parkWait()
{
    s_pauseNow       = true;
    s_parkWait       = true;
    s_wSecond        = false;
    TIM10->CH1CVR_32 = TIM10->CNT_32 + CFG_ACQ_DUE_WAIT;
    TIM10->INTFR     = (uint16_t)~TIM_CC1IF;
}

void slotNote(uint32_t c, uint32_t tx, uint32_t rx)
{
    const DacSlot::Stats &s = DacSlot::stats();
    const uint32_t        a = TIM9->CNT_32, b = TIM4->CNT_32, now = micros();
    s_note = {c, tx, rx, s.writes, now - s.us, now - s_aimUs, s.phase, s.at, (uint16_t)((a + CFG_ACQ_PERIOD_CNT - b) % CFG_ACQ_PERIOD_CNT), Spi2::inSlot(),
              (uint16_t)Dma::ch(CFG_DMA_SPI2_RX_CH)->CNTR};
}

/* Are the samples in their places? Also from interrupts. Interrupts off. false = cannot be told at this count. */
bool slotLook()
{
    const uint32_t c = TIM9->CNT_32, p = TIM10->CNT_32;
    const uint32_t tp = txPos(), rp = rxPos(), d = (tp - rp) & kMask;
    const uint32_t e = TIM9->CNT_32;
    const SlotLogic::Look l = s_late.see(SlotLogic::look(c, e, e >= c && TIM10->CNT_32 == p, d), d, p);
    if (l == SlotLogic::Look::Moved) {
        if (!s_shifted) {
            slotNote(c, tp, rp);
        }
        s_shifted = true;
    } else if (l != SlotLogic::Look::Unsure) {
        uint32_t behind;
        s_sure.see(l, rxAbsLocked(behind), DacSlot::stats().writes, Spi2::inSlot());
    }
    return l != SlotLogic::Look::Unsure;
}

void slotDone()
{
    DacSlot::finish();
    (void)slotLook();
    Eth::writeOver();   /* a frame that waited for it goes now */
    Usb::writeOver();
}

void onPark()
{
    Crit c;
    s_pauseNow = false;
    if (DacSlot::on() && s_state == St::Run) {   /* between two frames: none is lost */
        (void)slotLook();   /* after the write before this one */
        const uint8_t *b = Spi2::toSlot(slotDone);
        if (b) {
            (void)DacSlot::arm(b);
            s_slotWait = !SlotLogic::writeMayStart(s_wOn, s_wBlank) || !DacSlot::tryStart();
            if (s_slotWait) {
                TIM9->INTFR     = (uint16_t)~TIM_UIF;
                TIM9->DMAINTENR = TIM_UIE;
            }
            return;
        }
    }
    if (s_state == St::Run && changeDue()) {
        parkWait();
        return;
    }
    pauseStart();
}

/* The DAC frame is done (Spi2's DMA interrupt): frames on at the next period on the right half of the pump. Even frames
 * stay in even periods, so every current sample keeps its place in the pump period (lockPump).
 * TIM4 starts with a count of so many whole periods under zero: it reaches 0 with TIM9, so the moment of this code does
 * not matter and nothing is tried again (RM 15.4.10: TIM4 has 16 bits, 65535 goes on to 0). */
void onDacDone()
{
    if (s_state != St::Paused) {
        return;   /* stopped meanwhile */
    }
    step(2u);
    if (Spi2::parked()) {   /* another DAC write came first */
        s_pauseUs = micros();
        Spi2::runParked(onDacDone);
        return;
    }
    spiAcqMode();
    muxSet(kRx, CFG_DMAREQ_SPI2_RX - 1u);
    Crit           c;
    const uint32_t at  = txAbsLocked();
    const uint32_t old = TIM9->CNT_32;
    uint32_t       now = TIM10->CNT_32;
    const uint32_t cnt = TIM9->CNT_32;
    if (cnt < old) {
        now = TIM10->CNT_32;   /* a new period began between the two */
    }
    /* Five: any period, the pump repeats every period; this one still, when its frame is not due yet. */
    const uint32_t first = !CFG_ACQ_FIVE ? now + (((now ^ at) & 1u) ? 1u : 2u)
                         : cnt + CFG_ACQ_REQ_GUARD_CNT + CFG_ACQ_NS_CNT(150u) < CFG_ACQ_REQ_CNT ? now : now + 1u;
    if (CFG_ACQ_FIVE) {   /* conversions went on with the last channel word: frame 'at' brings that channel, not the one before */
        s_acqTx[(at - s_lag) & kMask] = s_acqTx[(at - 1u) & kMask];
    }
    cnvRun();   /* CNV pulses without a clock until then: conversions nobody reads */
    uint32_t pos = TIM9->CNT_32;
    uint32_t ago = (first - now) * CFG_ACQ_PERIOD_CNT;
    if (pos < cnt) {
        ago -= CFG_ACQ_PERIOD_CNT;   /* TIM9 went round since 'cnt' */
    }
    TIM4->CNT_32 = (uint16_t)(pos - ago);
    TIM4->CTLR1  = TIM_CEN;
    if (s_resHead - s_resTail < CFG_ACQ_RESUMES) {
        s_res[s_resHead & (CFG_ACQ_RESUMES - 1u)] = at;
        if (CFG_ACQ_FIVE) {
            const uint32_t gone = first - s_pauseP0;
            s_resLen[s_resHead & (CFG_ACQ_RESUMES - 1u)] = (uint8_t)(gone > 255u ? 255u : gone);
        }
        s_resHead                                 = s_resHead + 1u;
    } else {
        s_resFull++;
    }
    step(3u);
    s_lastResume    = at;
    s_frameOff      = at - first;
    s_lastPause     = first - s_pauseP0;
    s_pausedPeriods = s_pausedPeriods + s_lastPause;
    s_pauseMax      = s_lastPause > s_pauseMax ? s_lastPause : s_pauseMax;
    s_pauseLong += s_lastPause > CFG_ACQ_PAUSE_LONG ? 1u : 0u;
    s_pauses        = s_pauses + 1u;
    s_state         = s_pauseFrom;
    if (s_wOn) {
        /* the first frames after a pause are not current samples, nor those of a range left just before it */
        const uint32_t ok = at + CFG_ACQ_RESUME_WATCH;
        s_wFirst          = ((before(ok, s_wNew) ? s_wNew : ok) + 1u) & ~1u;
        s_wAfter          = true;
        s_wSecond         = false;   /* this pause came between the two: TIM10 CH1 is the first sample's again */
        blankFor(s_wFirst + 1u - at + (first - TIM10->CNT_32));   /* the period after it: it is in */
    }
}

/* ---------------------------------------------------------------- reader */

void serve(uint8_t ch, uint16_t code)
{
    s_req.active          = false;
    Adc51701::DoneFn done = s_req.done;
    s_served++;
    if (done) {
        done(true, ch, code, s_req.ctx);
    }
}

void statAdd(Stat &s, uint16_t code)
{
    if (s.n == 0u) {
        s.ref = s.mn = s.mx = code;
    }
    const int32_t d = (int32_t)code - (int32_t)s.ref;
    s.sum += d;
    s.sum2 += (uint64_t)((int64_t)d * d);
    if (code < s.mn) s.mn = code;
    if (code > s.mx) s.mx = code;
    s.n++;
}

/* One current sample into every open block. A channel change starts the blocks over. */
void noiseAdd(uint8_t ch, uint16_t code)
{
    if (ch != s_nzCh) {
        memset(s_nz, 0, sizeof(s_nz));
        s_nzCh  = ch;
        s_nzRef = code;
    }
    const int32_t d = (int32_t)code - (int32_t)s_nzRef;
    for (uint8_t j = 0u; j < kNzN; j++) {
        Block &b = s_nz[j];
        b.acc += d;
        if (++b.k >= kNzLen[j]) {
            b.sum += b.acc;
            b.sum2 += (uint64_t)((int64_t)b.acc * b.acc);
            b.n++;
            b.acc = 0;
            b.k   = 0u;
        }
    }
}

void process(uint32_t i)
{
    const uint16_t code = s_acqRx[i & kMask];
    const uint8_t  ch   = chOf(s_acqTx[(i - s_lag) & kMask]);
    uint8_t        st   = kValid;
    bool           sat  = false;
    if (s_validWait && before(i, s_validFrom)) {
        st = kDrop;
    } else {
        s_validWait = false;
        while (s_resTail != s_resHead && !before(i, s_res[s_resTail & (CFG_ACQ_RESUMES - 1u)] + CFG_ACQ_RESUME_DROP)) {
            s_resTail++;
        }
        if (s_resTail != s_resHead && !before(i, s_res[s_resTail & (CFG_ACQ_RESUMES - 1u)])) {
            st = kDrop;
        }
    }
    if (st == kValid && ch <= CFG_ADC_CH_SHUNT_20MR) {
        const uint32_t q = i;   /* frame i reads the conversion started in its own period (read after conversion) */
        while (s_epTail != s_epHead && !before(q, s_ep[s_epTail & (CFG_ACQ_EPOCHS - 1u)].frame)) {
            s_epCur = s_ep[s_epTail & (CFG_ACQ_EPOCHS - 1u)];
            s_epTail++;
            s_epSettle = true;
        }
        if (s_epSettle && !before(q, s_epCur.frame + CFG_ACQ_RANGE_SETTLE)) {
            s_epSettle = false;
        }
        /* IN0 reads only in low, IN1 in low and mid, IN2 always (a bypassed shunt reads near 0) */
        if (ch < chFor(s_epCur.range) || (ch != CFG_ADC_CH_SHUNT_20MR && s_epSettle)) {
            st = kBlank;
        } else if (code >= CFG_ACQ_SAT_CODE) {
            st  = kBlank;   /* no measurement, but the current is at least this: the short guard must see it */
            sat = true;
        }
    }
    /* an extra read of another range's amplifier: for its reader only, never part of the measured current (26.114) */
    const bool aux = s_req.active && s_req.auxPlaced && ch == s_req.ch && i == s_req.auxAt + s_lag && ch <= CFG_ADC_CH_SHUNT_20MR;
    /* the sample after the 24 V read carries that channel's charge: -83 codes on OUT+, -197 on the current [V] 26.321 */
    const bool after24 = ch != CFG_ADC_CH_PSU && chOf(s_acqTx[(i - s_lag - 1u) & kMask]) == CFG_ADC_CH_PSU;
    if ((aux || after24) && st == kValid) {
        st = kBlank;
    }
    s_acqFlags[i & kMask] = (uint8_t)(ch | (st << 4));
    if (st == kDrop) {
        s_drops++;
        return;
    }
    if (s_req.active && !after24 && ch == s_req.ch && !before(i, s_req.after)) {
        serve(ch, code);   /* a raw reading, as a single read gives */
    }
    if (st == kBlank) {
        s_blanks++;
        if (sat) {
            s_curSumNa += naOf(ch, code);
            s_curN++;
        }
        return;
    }
    statAdd(s_stat[ch], code);
    if (ch <= CFG_ADC_CH_LDO_VOLT) {
        s_step[ch].n++;
        s_step[ch].sum += code;
        Acq::Ends &e = s_ends[ch];
        e.lo = code < e.lo ? code : e.lo;
        e.hi = code > e.hi ? code : e.hi;
    }
    if (ch == CFG_ADC_CH_LDO_VOLT) {
        const uint16_t both = code < s_outPrev ? code : s_outPrev;
        s_outHi   = both > s_outHi ? both : s_outHi;
        s_outPrev = code;
        s_outLast = code;
        s_outN++;
    }
    if (ch <= CFG_ADC_CH_SHUNT_20MR) {
        if (s_nzMs != 0u) {
            noiseAdd(ch, code);
        }
        s_curSumNa += naOf(ch, code);
        s_curN++;
    }
}

/* Five order: takes off what the channel before left in each sample, in the ring, once, before anyone reads it. */
ChannelCarry::State s_cs;
bool                s_carry = true;   /* 'acq carry 0': raw, for the bench */

PA_HOT void settleRun(uint32_t from, uint32_t to)
{
    ChannelCarry::State c = s_cs;
    for (uint32_t i = from; i != to; i++) {
        uint16_t &r = s_acqRx[i & kMask];
        r = ChannelCarry::next(c, r, chOf(s_acqTx[(i - s_lag) & kMask]) <= CFG_ADC_CH_SHUNT_20MR);
    }
    s_cs = c;
}

/* After a pause the input has settled on its channel: nothing carried into the first sample, nor the second. */
PA_HOT void settle(uint32_t from, uint32_t to)
{
    const uint32_t head = s_resHead;
    for (uint32_t t = s_resTail; t != head; t++) {
        const uint32_t r = s_res[t & (CFG_ACQ_RESUMES - 1u)];
        if (before(r, from)) {
            continue;
        }
        if (!before(r, to)) {
            break;
        }
        settleRun(from, r);
        from = r;
        ChannelCarry::settled(s_cs);
    }
    settleRun(from, to);
}

/* The stream tells where the clock ran on: 7 periods at most in one sample, the rest in the ones after it. */
void markPause(uint32_t at, uint32_t len, uint32_t to)
{
    s_moreLen = 0u;
    for (; len != 0u; at++) {
        if (!before(at, to)) {
            s_moreAt  = at;
            s_moreLen = len;
            return;
        }
        const uint32_t n = len > 7u ? 7u : len;
        s_acqFlags[at & kMask] |= (uint8_t)CFG_ACQ_PAUSE_FLAG(n);
        len -= n;
    }
}

void markPauses(uint32_t tail, uint32_t from, uint32_t to)
{
    if (s_moreLen != 0u) {
        markPause(s_moreAt, s_moreLen, to);
    }
    for (const uint32_t head = s_resHead; tail != head; tail++) {
        const uint32_t r = s_res[tail & (CFG_ACQ_RESUMES - 1u)];
        if (!before(r, from) && before(r, to)) {
            markPause(r, s_resLen[tail & (CFG_ACQ_RESUMES - 1u)], to);
        }
    }
}

/* Plain pairs from i on, up to end: no pause, range change, single read or noise test in them. Pairs done, 0 = process()
 * takes this sample. Entries an interrupt adds meanwhile are for frames after end. */
uint32_t plainPairs(uint32_t i, uint32_t end)
{
    if (((i | s_lag) & 1u) != 0u || s_validWait || s_epSettle || s_nzMs != 0u) {
        return 0u;
    }
    const uint32_t head = s_resHead;
    uint32_t       tail = s_resTail;
    while (tail != head && !before(i, s_res[tail & (CFG_ACQ_RESUMES - 1u)] + CFG_ACQ_RESUME_DROP)) {
        tail++;
    }
    s_resTail = tail;
    if (tail != head) {
        const uint32_t r = s_res[tail & (CFG_ACQ_RESUMES - 1u)];
        end = before(r, end) ? r : end;
    }
    if (s_epTail != s_epHead) {
        const uint32_t f = s_ep[s_epTail & (CFG_ACQ_EPOCHS - 1u)].frame;
        end = before(f, end) ? f : end;
    }
    const uint32_t at = (i - s_lag) & kMask, k = i & kMask;
    const uint16_t wi = s_acqTx[at];
    const uint8_t  ch = chOf(wi);
    if (ch > CFG_ADC_CH_SHUNT_20MR || ch < chFor(s_epCur.range) || s_acqRx[k] >= CFG_ACQ_SAT_CODE ||
        chOf(s_acqTx[(at - 1u) & kMask]) == CFG_ADC_CH_PSU) {
        return 0u;
    }
    if (s_req.active && (s_req.ch == ch || s_req.ch == CFG_ADC_CH_LDO_VOLT)) {   /* another channel has another CFG word */
        end = before(s_req.after, end) ? s_req.after : end;
    }
    Stat &si = s_stat[ch], &sv = s_stat[CFG_ADC_CH_LDO_VOLT];
    if (!before(i + 1u, end) || si.n == 0u || sv.n == 0u) {
        return 0u;
    }
    uint32_t       n    = (end - i) / 2u;
    const uint32_t room = (kN - (at > k ? at : k)) / 2u;   /* neither ring wraps */
    n = n > room ? room : n;
    n = n > SamplePairs::kMost ? SamplePairs::kMost : n;
    SamplePairs::Work w;
    w.tx    = &s_acqTx[at];
    w.rx    = &s_acqRx[k];
    w.flags = &s_acqFlags[k];
    w.words = (uint32_t)wordFor(CFG_ADC_CH_LDO_VOLT) << 16 | wi;
    w.both  = (uint32_t)wi << 16 | wi;
    w.tags  = (uint32_t)CFG_ADC_CH_LDO_VOLT << 8 | ch;   /* kValid */
    w.low   = ch == CFG_ADC_CH_SHUNT_200R;
    Acq::Ends &ei = s_ends[ch], &ev = s_ends[CFG_ADC_CH_LDO_VOLT];   /* the ends of the step cost nothing here: those since 'acq stats' take them over below */
    w.i.ref = si.ref; w.i.mn = ei.lo; w.i.mx = ei.hi;
    w.v.ref = sv.ref; w.v.mn = ev.lo; w.v.mx = ev.hi;
    w.prev  = s_outPrev;
    w.high  = s_outHi;
    n = SamplePairs::run(w, n);
    if (n == 0u) {
        return 0u;
    }
    const uint32_t ni = 2u * n - w.nv;
    ei = {w.i.mn, w.i.mx};
    ev = {w.v.mn, w.v.mx};
    si.mn = w.i.mn < si.mn ? w.i.mn : si.mn; si.mx = w.i.mx > si.mx ? w.i.mx : si.mx;
    sv.mn = w.v.mn < sv.mn ? w.v.mn : sv.mn; sv.mx = w.v.mx > sv.mx ? w.v.mx : sv.mx;
    si.sum += w.i.sum; si.sum2 += w.i.sum2; si.n += ni;
    sv.sum += w.v.sum; sv.sum2 += w.v.sum2; sv.n += w.nv;
    s_step[ch].n += ni;
    s_step[ch].sum += (uint32_t)w.i.sum + ni * si.ref;
    s_step[CFG_ADC_CH_LDO_VOLT].n += w.nv;
    s_step[CFG_ADC_CH_LDO_VOLT].sum += (uint32_t)w.v.sum + w.nv * sv.ref;
    s_outPrev = s_outLast = w.prev;
    s_outHi   = w.high;
    s_outN += w.nv;
    s_curSumNa += ch == 0u ? (int64_t)w.cur
                : (int64_t)w.cur * (int32_t)(1000000u / (ch == 1u ? CFG_SHUNT_2R_NV_PER_UA : CFG_SHUNT_20MR_NV_PER_UA));
    s_curN += ni;
    return n;
}
static_assert(CFG_SHUNT_200R_NV_PER_UA == 4000000u, "SamplePairs: IN0 nA = uV / 4");
static_assert((uint64_t)CFG_VREF_UV * 2u * SamplePairs::kMost < 0x7FFFFFFFu, "SamplePairs: the current sum holds a run");

PA_COLD void runSay()
{
    Debug::printf("  acq running: %lu SPS, IN3 + IN%u (%s), lag %u %s\r\n", (unsigned long)CFG_ACQ_SPS, s_iCh,
                  RangeCmp::name(s_range), s_lag, s_lagMeasured ? "measured" : "default (no IN4 code)");
}

/* Probe: the IN4 word went out at s_probeAt; the frame it comes back in gives the lag. */
void probeCheck(uint32_t rx)
{
    if (before(rx, s_probeAt + CFG_ACQ_LAG_MAX + 1u)) {
        return;
    }
    if (!before(s_lastResume + CFG_ACQ_RESUME_DROP + CFG_ACQ_LAG_MAX, s_probeAt) && s_pauses != 0u) {
        Crit c;   /* a DAC pause hit the probe: again, further on */
        probePlace(txAbsLocked() + CFG_ACQ_PROBE_AT);
        return;
    }
    uint8_t hits = 0u, lag = CFG_ACQ_LAG;
    for (uint8_t k = 1u; k <= CFG_ACQ_LAG_MAX; k++) {
        if (s_acqRx[(s_probeAt + k) & kMask] >= CFG_ACQ_PROBE_MIN_CODE) {
            hits++;
            lag = k;
        }
    }
    if (hits > 1u) {
        abortWith(6u, "lag probe: IN4 in more than one frame, data not clean");
        return;
    }
    {
        Crit           c;
        const uint32_t tx = txAbsLocked();
        if (s_state != St::Probe) {
            return;   /* a pause began: next pass */
        }
        s_lag         = lag;
        s_lagMeasured = (hits == 1u);
        s_range       = physRange();   /* with interrupts off: no range edge between this and s_plan */
        s_aim         = s_range;
        s_iCh         = chFor(s_range);
        s_wordI       = wordFor(s_iCh);
        s_fill.to = tx + CFG_ACQ_FILL_GUARD;
        fillLocked(tx, CFG_ACQ_FILL_NEAR);
        s_validFrom    = tx + CFG_ACQ_FILL_GUARD + s_lag + 1u;   /* the first frame planned, after its lag */
        s_epCur.frame  = s_validFrom - CFG_ACQ_RANGE_SETTLE;
        s_epCur.range  = s_range;
        s_validWait    = true;
        s_epSettle     = false;   /* settled from the first valid frame on */
        s_epHead = s_epTail = 0u;
        s_plan         = true;
        s_state        = St::Run;
    }
    s_rd = rx;   /* probe frames are not data */
    s_contFrom = rx;   /* S16 */
    windowReset();
    runSay();
}

PA_COLD void slipSay(const SlotLogic::Note &n)
{
    Debug::printf("\r\n  slip at %lu: TX %lu RX %lu, write %lu %lu us ago (%u, phase %d, slot %u), range %lu us ago, TIM4 %u, eth %lx, mode %u\r\n",
                  (unsigned long)n.c, (unsigned long)n.tx, (unsigned long)n.rx, (unsigned long)n.writes, (unsigned long)n.sinceWriteUs, (unsigned)n.startAt,
                  (int)n.phase, n.inSlot ? 1u : 0u, (unsigned long)n.sinceRangeUs, (unsigned)n.tim4Late, (unsigned long)DacSlot::eth(), (unsigned)n.ctlLeft);
}

/* A word was lost: the fault stays, the samples begin again, right. */
PA_COLD void slipped(uint16_t kind, const char *why)
{
    s_slips++;
    if (DacSlot::on() && s_slotSlips.tooMany(millis())) {
        s_slotUse = false;
        Debug::printf("\r\n  DAC slot off: %u slips in a minute, a DAC write pauses the ADC again\r\n", (unsigned)CFG_SLOT_SLIPS);
    }
    const SlotLogic::Note n = s_note;
    s_note = {};
    if (n.writes != 0u) {
        slipSay(n);
    }
    abortWith(kind, why);
    (void)Acq::start();
}

/* Frames the reader may be behind. Further back the DMA and the plan write over what it reads: a current was taken for OUT+,
 * 11.038 V at 3.5 V set, and the output was switched off [V] 12-29 */
constexpr uint32_t kBehind = kN - CFG_ACQ_FILL_AHEAD - CFG_ACQ_LAG_MAX - CFG_ACQ_LOG_MAX;
static_assert(CFG_ACQ_SLICE * 4u <= CFG_ACQ_LOG_MAX, "a slice at 1 us a frame ends inside the margin");

/* Skip to a quarter ring back, count what was lost. Rare, and the time is lost already */
PA_COLD void fellBehind(uint32_t rx)
{
    const uint32_t keep = kN / 4u;
    s_overruns++;
    s_drops += (rx - s_rd) - keep;
    s_rd = rx - keep;
    s_contFrom = s_rd;   /* S16: frames before it were never processed */
    raiseOnce(4u);
}

/* The pass with the most time a frame, of 1000 frames and more (PassMeter.h) */
struct Slow {
    uint32_t us, frames, one, runs, irq[PassMeter::kIrqs], n[PassMeter::kIrqs];
} s_slow;

PA_COLD void slowSay()
{
    static PA_COLD_DATA const char *const kName[PassMeter::kIrqs] = {"limit", "ramp", "pair", "new range", "slot", "ring", "plan", "edge", "eth", "tx"};
    const Slow w = s_slow;
    s_slow = {};
    Debug::printf("  slowest pass: %lu us for %lu frames, %lu one by one, %lu runs; interrupts, us and times:", (unsigned long)w.us, (unsigned long)w.frames,
                  (unsigned long)w.one, (unsigned long)w.runs);
    for (uint8_t k = 0u; k < PassMeter::kIrqs; k++) {
        if (w.n[k] != 0u) {
            Debug::printf(" %s %lu %lu,", kName[k], (unsigned long)(w.irq[k] / (SysTick0->CMP / 1000u)), (unsigned long)w.n[k]);
        }
    }
    Debug::printf("\r\n");
}

void consume()
{
    uint32_t d, rx, sure;
    /* Two stretches of 0.2 us in a period tell nothing, each look takes 0.1 us: 4 at most, or the samples wait for the next pass */
    for (uint8_t k = 0u; k < 4u && DacSlot::on(); k++) {
        Crit c;
        if (slotLook()) {
            break;
        }
    }
    {
        Crit c;
        rx   = rxAbsLocked(d);
        s_sure.see(SlotLogic::Look::Unsure, rx, DacSlot::stats().writes, Spi2::inSlot());
        sure = DacSlot::on() ? s_sure.to : rx;
    }
    if (d > 1u || s_shifted) {
        slipped(1u, "TX and RX DMA out of step (lost frame)");
        return;
    }
    if (!s_plan) {
        if (s_state == St::Probe) {
            probeCheck(rx);   /* during a pause in the probe: wait */
        }
        return;
    }
    if (rx - s_rd > kBehind) {
        fellBehind(rx);
    }
    if (before(sure, s_rd)) {
        return;   /* nothing new that is known to be right: next pass */
    }
    uint32_t end = sure;
    if (end - s_rd > CFG_ACQ_PASS_MAX) {
        end = s_rd + CFG_ACQ_PASS_MAX;
    }
    const uint32_t from = s_rd, tail = s_resTail;
    const uint32_t t0 = micros();
    uint32_t       one = 0u, runs = 0u, was[PassMeter::kIrqs], wasN[PassMeter::kIrqs];
    for (uint8_t k = 0u; k < PassMeter::kIrqs; k++) {
        was[k]  = PassMeter::g_ticks[k];
        wasN[k] = PassMeter::g_n[k];
    }
    for (uint32_t i = from; i != end;) {
        if (i != from) {
            Crit c;
            if (rxAbsLocked(d) - i > kBehind) {
                end = i;   /* the next pass skips and counts */
                break;
            }
        }
        const uint32_t to = end - i > CFG_ACQ_SLICE ? (i + CFG_ACQ_SLICE) & ~1u : end;
        if (CFG_ACQ_FIVE && s_carry) {
            settle(i, to);
        }
        while (i != to) {
            const uint32_t n = plainPairs(i, to);
            if (n != 0u) {
                i += 2u * n;
                runs++;
            } else {
                process(i++);
                one++;
            }
        }
    }
    if (CFG_ACQ_FIVE) {
        markPauses(tail, from, end);
    }
    if (end - from >= 1000u) {
        const uint32_t us = micros() - t0;
        if (us * (s_slow.frames | 1u) > s_slow.us * (end - from)) {
            s_slow.us     = us;
            s_slow.frames = end - from;
            s_slow.one    = one;
            s_slow.runs   = runs;
            for (uint8_t k = 0u; k < PassMeter::kIrqs; k++) {
                s_slow.irq[k] = PassMeter::g_ticks[k] - was[k];
                s_slow.n[k]   = PassMeter::g_n[k] - wasN[k];
            }
        }
    }
    s_rd = end;
    if (s_rd - s_contFrom > CFG_ACQ_CONT_MAX) {
        s_contFrom = s_rd - CFG_ACQ_CONT_MAX;   /* S16: readers compare frame numbers in 31 bits (26.199) */
    }
}

/* ---------------------------------------------------------------- producer and checks (task) */

void produce()
{
    Acq::rangeChanged();   /* safety net: ChargePump and the comparator edge call it at once */
    for (uint32_t k = 0u; k < CFG_ACQ_FILL_AHEAD / CFG_ACQ_FILL_STEP; k++) {
        Crit s;   /* one step, then the interrupts get their turn */
        const uint32_t t = txAbsLocked();
        fillLocked(t, CFG_ACQ_FILL_STEP);
        if (!before(s_fill.to, t + CFG_ACQ_FILL_AHEAD)) {
            break;
        }
    }
    Crit           c;
    fillLocked(txAbsLocked(), CFG_ACQ_FILL_STEP);
    if (s_req.active && !planned(s_req.ch)) {
        if (s_req.auxPlaced && before(s_req.auxAt + s_lag + CFG_ACQ_RESUME_DROP + 1u, s_rd)) {
            s_req.auxPlaced = false;   /* its sample was dropped (a pause): place it again */
        }
        if (!s_req.auxPlaced) {
            /* A fresh position: after a late pass the fill above writes hundreds of words, and a frame 8 ahead of the
             * old one may be out already. Its IN3 sample would then be tagged IN4 (HW-26 26.16: false supply drop). */
            uint32_t f = txAbsLocked() + CFG_ACQ_FILL_GUARD;
            f += (f & 1u) == (s_auxEven ? 1u : 0u) ? 1u : 0u;   /* an IN3 frame (odd), or the current's */
            s_acqTx[f & kMask] = wordFor(s_req.ch);
            s_req.auxPlaced    = true;
            s_req.auxAt        = f;
            s_aux++;
        }
    }
}

/* How long this DAC pause has taken, us; 0 = none. One read: with interrupts on, a pause that starts after the clock
 * was read looks 2^32 us old (HW-26 26.41). */
uint32_t pauseAge()
{
    Crit c;
    return s_state == St::PauseReq || s_state == St::Paused ? usSince(s_pauseUs) : 0u;
}

void checks()
{
    const St st = s_state;
    if (s_dmaErr) {
        abortWith(3u, "DMA transfer error");
        return;
    }
    if ((st == St::Run || st == St::Probe) && (SPI2->STATR & SPI_STATR_OVR)) {
        slipped(2u, "SPI2 overrun (a word was lost)");
        return;
    }
    if (pauseAge() > CFG_ACQ_PAUSE_MAX_US) {
        abortWith(5u, "DAC pause too long, bus handed back");
        return;
    }
    if (st == St::Run && msSince(s_gcMs) >= CFG_ACQ_GAP_CHECK_MS) {
        uint32_t p, f, pa, pn;
        {
            Crit c;
            p  = TIM10->CNT_32;
            f  = txAbsLocked();
            pa = s_pausedPeriods;
            pn = s_pauses;
        }
        if (s_gcMs != 0u && (s_gcP | s_gcF) != 0u) {
            const int32_t missing = (int32_t)((p - s_gcP) - (f - s_gcF) - (pa - s_gcPa));
            const int32_t tol     = (int32_t)(pn - s_gcN) + 2;
            if (missing > tol) {
                s_gapPeriods += (uint32_t)missing;
                raiseOnce(7u);
            }
        }
        s_gcMs = millis();
        s_gcP  = p;
        s_gcF  = f;
        s_gcPa = pa;
        s_gcN  = pn;
    }
}

void requestTimeout()
{
    if (s_req.active && (uint32_t)(micros() - s_req.t0) > CFG_ACQ_READ_TIMEOUT_US) {
        s_req.active          = false;
        s_timeouts++;
        Adc51701::DoneFn done = s_req.done;
        if (done) {
            done(false, s_req.ch, 0u, s_req.ctx);
        }
    }
}

/* ---------------------------------------------------------------- console */

PA_COLD uint64_t isqrt64(uint64_t v)
{
    uint64_t res = 0u, one = 1ull << 62;
    for (uint8_t k = 0u; k < 32u; k++) {
        if (v >= res + one) {
            v -= res + one;
            res = (res >> 1) + one;
        } else {
            res >>= 1;
        }
        one >>= 2;
    }
    return res;
}

inline int64_t nvOfMilli(int64_t mc) { return mc * 9765625 / 256000; }   /* milli-codes to nV: x 2.5 V / 65536 */

/* The quantity a channel stands for, from pin nV (abs) or a pin nV spread (abs = false). */
PA_COLD void physical(char *out, size_t n, uint8_t ch, int64_t nv, bool abs)
{
    char b[CFG_FIXED_WIDTH + 4];
    if (ch <= CFG_ADC_CH_SHUNT_20MR) {
        const int64_t d  = abs ? nv - (int64_t)CFG_INA_REF_UV * 1000 : nv;
        const int64_t na = ch == 0u ? d * 1000 / CFG_SHUNT_200R_NV_PER_UA
                         : ch == 1u ? d * 1000 / CFG_SHUNT_2R_NV_PER_UA
                                    : d * 1000 / CFG_SHUNT_20MR_NV_PER_UA;
        if (ch == 0u) {
            Fmt::format(out, n, "%s uA", Debug::fixed(b, sizeof(b), (int32_t)na, 3));
        } else if (ch == 1u) {
            Fmt::format(out, n, "%s mA", Debug::fixed(b, sizeof(b), (int32_t)na, 6));
        } else {
            Fmt::format(out, n, "%s mA", Debug::fixed(b, sizeof(b), (int32_t)(na / 1000), 3));
        }
    } else if (ch == CFG_ADC_CH_LDO_VOLT || ch == CFG_ADC_CH_PSU) {
        const uint32_t ppm = ch == CFG_ADC_CH_LDO_VOLT ? CFG_DIV_LDO_VOLT_PPM : CFG_DIV_PSU_PPM;
        Fmt::format(out, n, "%s V", Debug::fixed(b, sizeof(b), (int32_t)(nv * 10 / (int64_t)ppm), 4));
    } else {
        out[0] = '\0';
    }
}

PA_COLD const char *physName(uint8_t ch)
{
    return ch <= CFG_ADC_CH_SHUNT_20MR ? "I" : ch == CFG_ADC_CH_LDO_VOLT ? "OUT+" : ch == CFG_ADC_CH_PSU ? "24 V in" : "";
}

PA_COLD void cmdStatus()
{
    uint32_t d, rx, tx;
    {
        Crit c;
        rx = rxAbsLocked(d);
        tx = txAbsLocked();
    }
    const St st = s_state;
    Debug::printf("  acq %s, %lu SPS, SCK %lu MHz, lag %u %s", kStName[(uint8_t)st], (unsigned long)CFG_ACQ_SPS,
                  (unsigned long)(kSckHz / 1000000u), s_lag, s_lagMeasured ? "(measured)" : "(default)");
    if (st == St::Off) {
        Debug::printf(", last run %lu frames\r\n", (unsigned long)s_rd);
        return;
    }
    Debug::printf(", IN3 + IN%u (%s), frames %lu, reader behind %lu\r\n", s_iCh, RangeCmp::name(s_range),
                  (unsigned long)tx, (unsigned long)(rx - s_rd));
    Debug::printf("  DAC slot %s: %lu writes, %lu late, phase %d to %d, %lu off phase, longest wait %u\r\n", DacSlot::on() ? "on" : "off",
                  (unsigned long)DacSlot::stats().writes, (unsigned long)DacSlot::stats().retries,
                  (int)DacSlot::stats().phMin, (int)DacSlot::stats().phMax, (unsigned long)DacSlot::stats().offPhase, (unsigned)DacSlot::stats().waitMax);
    const DacSlot::Turns &t = DacSlot::turns();
    Debug::printf("  %s: %lu waited, %lu us mean, %u most, %lu went\r\n", !DacSlot::framesApart() ? "off" : DacSlot::besideFrames() ? "beside" : "one by one",
                  (unsigned long)t.held, (unsigned long)(t.held != 0u ? t.us / t.held : 0u), (unsigned)t.most, (unsigned long)t.forced);
    Debug::printf("  DAC pause %lu at most, %lu over %u, %lu out of step, late trips %lu, early %lu\r\n", (unsigned long)s_pauseMax,
                  (unsigned long)s_pauseLong, (unsigned)CFG_ACQ_PAUSE_LONG, (unsigned long)s_phaseBad,
                  (unsigned long)s_tripLate, (unsigned long)s_tripEarly);
#if CFG_ACQ_PAUSE_STEPS
    for (uint32_t k = 0u; k < 2u; k++) {
        const uint32_t *t = k == 0u ? s_pt : s_ptMax;
        Debug::printf("  DAC pause steps %s: in %lu, sent %lu, done %lu, frames %lu counts of 5 ns\r\n", k == 0u ? "last" : "longest", (unsigned long)t[0], (unsigned long)t[1], (unsigned long)t[2], (unsigned long)t[3]);
    }
#endif
    Debug::printf("  pauses %lu (%lu periods), drops %lu, blanks %lu, gaps %lu, overruns %lu, slips %lu\r\n",
                  (unsigned long)s_pauses, (unsigned long)s_pausedPeriods, (unsigned long)s_drops,
                  (unsigned long)s_blanks, (unsigned long)s_gapPeriods, (unsigned long)s_overruns,
                  (unsigned long)s_slips);
    Debug::printf("  reads %lu, aux %lu, timeouts %lu, full: range %lu, pause %lu, late plan %lu\r\n",
                  (unsigned long)s_served, (unsigned long)s_aux, (unsigned long)s_timeouts,
                  (unsigned long)s_epFull, (unsigned long)s_resFull, (unsigned long)s_fill.late);
}

PA_COLD void cmdStats()
{
    if (s_state == St::Off && s_rd == 0u) {
        Debug::printf("  no data: 'acq start'\r\n");
        return;
    }
    uint32_t p, f;
    {
        Crit c;
        p = TIM10->CNT_32;
        f = txAbsLocked();
    }
    const uint32_t us = usSince(s_winUs);
    if (us == 0u) {
        return;
    }
    const uint32_t dp  = p - s_winPeriods;
    const uint32_t df  = f - s_winFrames;
    char           a[CFG_FIXED_WIDTH], b[CFG_FIXED_WIDTH], c2[CFG_FIXED_WIDTH], e[CFG_FIXED_WIDTH];
    const uint32_t set = CFG_ACQ_TIM_HZ / ((uint32_t)TIM9->PSC + 1u) / (TIM9->ATRLR_32 + 1u);
    Debug::printf("  window %s s: TIM9 set %lu Hz, counted %lu /s, frames %lu /s, pauses %lu (%lu periods), gaps %lu\r\n",
                  Debug::fixed(a, sizeof(a), (int32_t)(us / 1000u), 3), (unsigned long)set,
                  (unsigned long)((uint64_t)dp * 1000000u / us), (unsigned long)((uint64_t)df * 1000000u / us),
                  (unsigned long)(s_pauses - s_winPauses), (unsigned long)(s_pausedPeriods - s_winPaused),
                  (unsigned long)(s_gapPeriods - s_winGaps));
    for (uint8_t ch = 0u; ch < CFG_ADC_CHANNELS; ch++) {
        const Stat &s = s_stat[ch];
        if (s.n == 0u) {
            continue;
        }
        const int64_t  meanD = s.sum * 1000 / (int64_t)s.n;                       /* milli-codes from ref */
        const int64_t  mc    = (int64_t)s.ref * 1000 + meanD;
        const uint64_t e2    = (s.sum2 / s.n) * 1000000u + (s.sum2 % s.n) * 1000000u / s.n;
        const int64_t  var   = (int64_t)e2 - meanD * meanD;
        const int64_t  rmsMc = (int64_t)isqrt64(var > 0 ? (uint64_t)var : 0u);
        const int64_t  nvMean = nvOfMilli(mc), nvMin = nvOfMilli((int64_t)s.mn * 1000), nvMax = nvOfMilli((int64_t)s.mx * 1000);
        const int64_t  nvRms  = nvOfMilli(rmsMc);
        Debug::printf("  IN%u %-11s n %lu (%lu /s)  mean %s V  min %s  max %s  rms %s V\r\n", ch, kNet[ch],
                      (unsigned long)s.n, (unsigned long)((uint64_t)s.n * 1000000u / us),
                      Debug::fixed(a, sizeof(a), (int32_t)(nvMean / 1000), 6),
                      Debug::fixed(b, sizeof(b), (int32_t)(nvMin / 1000), 6),
                      Debug::fixed(c2, sizeof(c2), (int32_t)(nvMax / 1000), 6),
                      Debug::fixed(e, sizeof(e), (int32_t)(nvRms / 1000), 6));
        if (physName(ch)[0] != '\0') {
            char m[24], lo[24], hi[24], r[24];
            physical(m, sizeof(m), ch, nvMean, true);
            physical(lo, sizeof(lo), ch, nvMin, true);
            physical(hi, sizeof(hi), ch, nvMax, true);
            physical(r, sizeof(r), ch, nvRms, false);
            Debug::printf("      %s mean %s  min %s  max %s  rms %s\r\n", physName(ch), m, lo, hi, r);
        }
    }
    windowReset();
}

/* The window is over: one line per output rate, then off. */
PA_COLD void noisePrint()
{
    s_nzMs = 0u;
    if (s_nzCh >= CFG_ADC_CHANNELS) {
        Debug::printf("  noise: no current samples\r\n");
        return;
    }
    for (uint8_t j = 0u; j < kNzN; j++) {
        const Block &b = s_nz[j];
        if (b.n < 2u) {
            continue;
        }
        const int64_t  meanM = b.sum * 1000 / (int64_t)b.n;   /* milli-codes x block length */
        const uint64_t e2    = (b.sum2 / b.n) * 1000000u + (b.sum2 % b.n) * 1000000u / b.n;
        const int64_t  var   = (int64_t)e2 - meanM * meanM;
        const int64_t  nv    = nvOfMilli((int64_t)isqrt64(var > 0 ? (uint64_t)var : 0u)) / (int64_t)kNzLen[j];
        char           r[24];
        physical(r, sizeof(r), s_nzCh, nv, false);
        Debug::printf("  noise IN%u %lu SPS n %lu  %lu nV rms  I rms %s\r\n", s_nzCh,
                      (unsigned long)(CFG_ACQ_I_SPS / kNzLen[j]), (unsigned long)b.n, (unsigned long)nv, r);
    }
    Debug::printf("  noise end\r\n");
}

PA_COLD void cmdNoise(const char *arg)
{
    const unsigned long ms = strtoul(arg, nullptr, 10);
    if (ms < CFG_ACQ_NOISE_MIN_MS || ms > CFG_ACQ_NOISE_MAX_MS) {
        Debug::printf("  acq noise <%u..%u ms>\r\n", (unsigned)CFG_ACQ_NOISE_MIN_MS, (unsigned)CFG_ACQ_NOISE_MAX_MS);
        return;
    }
    s_nzCh = CFG_ADC_CHANNELS;   /* the first sample starts the blocks */
    s_nzT0 = millis();
    s_nzMs = (uint32_t)ms;
    Debug::printf("  noise: measuring %lu ms\r\n", ms);
}

PA_COLD void cmdAcq(uint8_t argc, char **argv)
{
    if (argc < 2 || strcmp(argv[1], "status") == 0) {
        cmdStatus();
    } else if (strcmp(argv[1], "pass") == 0) {
        slowSay();
    } else if (strcmp(argv[1], "start") == 0) {
        if (!Adc51701::up()) {
            Debug::printf("  TPC51701 down: 'check' for why\r\n");
        } else if (!Acq::start()) {
            Debug::printf("  already %s\r\n", kStName[(uint8_t)s_state]);
        } else {
            Debug::printf("  acq starting\r\n");
        }
    } else if (strcmp(argv[1], "stop") == 0) {
        Acq::stop();
        Debug::printf("  acq stopping\r\n");
    } else if (CFG_ACQ_FIVE && strcmp(argv[1], "carry") == 0) {
        if (argc >= 3) {
            s_carry = argv[2][0] != '0';
        }
        Debug::printf("  carry correction %s: voltage by table, current 1st %d, 2nd %d of 65536\r\n", s_carry ? "on" : "off", CFG_ACQ_CARRY_1, CFG_ACQ_CARRY_2);
    } else if (strcmp(argv[1], "slot") == 0 && argc >= 3) {
        s_slotUse = argv[2][0] != '0';
        if (argc >= 5) {
            DacSlot::tune((uint8_t)strtoul(argv[3], nullptr, 0), strtoul(argv[4], nullptr, 0));
        }
        for (uint32_t i = 0u; i < 4u; i++) {
            const DacSlot::Snap &n = DacSlot::g_snap[i];
            Debug::printf("  snap statr %04x ctlr1 %04x cnt %u bytes left %u ctl left %u tx %u rx %u\r\n", n.statr, n.ctlr1, n.cnt,
                          n.c3, n.c4, n.tx, n.rx);
        }
        Debug::printf("  n %lu spi ctlr1 %04x\r\n", (unsigned long)DacSlot::g_snapN, SPI2->CTLR1);
    } else if (strcmp(argv[1], "stats") == 0) {
        cmdStats();
#if CFG_ACQ_TUNE
    } else if (strcmp(argv[1], "tune") == 0 && argc >= 6) {
        for (uint8_t i = 0u; i < 4u; i++) {
            s_tune[i] = (uint16_t)strtoul(argv[2u + i], nullptr, 10);
        }
        Debug::printf("  tune %u %u %u %u, from the next start\r\n", s_tune[0], s_tune[1], s_tune[2], s_tune[3]);
#endif
    } else if (strcmp(argv[1], "noise") == 0 && argc >= 3) {
        cmdNoise(argv[2]);
    } else {
        Debug::printf("  acq start|stop|status|stats|noise <ms>\r\n");
    }
}

PA_COLD void cmdLog(uint8_t argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "trip") == 0) {
        if (s_logN != 0u || s_tripN == 0u) {
            Debug::printf(s_logN != 0u ? "  log busy\r\n" : "  no trip kept\r\n");
            return;
        }
        s_logPos  = 0u;
        s_logStep = CFG_ACQ_TRIP_STRIDE;
        s_logN    = s_tripN;
        return;
    }
    char         *end = nullptr;
    const unsigned long n = argc >= 2 ? strtoul(argv[1], &end, 0) : 0u;
    if (argc < 2 || end == argv[1] || *end != '\0' || n == 0u || n > CFG_ACQ_LOG_MAX) {
        Debug::printf("  usage: log <1..%u>\r\n", (unsigned)CFG_ACQ_LOG_MAX);
        return;
    }
    if (s_logN != 0u) {
        Debug::printf("  log busy\r\n");
        return;
    }
    uint32_t take = (uint32_t)n;
    if (take > s_rd) {
        take = s_rd;
    }
    if (take == 0u) {
        Debug::printf("  no samples: 'acq start'\r\n");
        return;
    }
    logKeep(s_rd - take, take, 1u);   /* read already, and still in the ring */
    s_logPos  = 0u;
    s_logStep = 1u;
    s_tripN   = 0u;   /* the same buffer */
    s_logN    = take;
    Debug::printf("  log %lu samples, oldest first, %lu ns per frame\r\n", (unsigned long)take, (unsigned long)kFrameNs);
}

PA_COLD void logLines()   /* console 'log' */
{
    uint8_t lines = 0u;
    while (s_logN != 0u && lines < CFG_ACQ_LOG_LINES_PASS && DbgUart::room() > CFG_DEBUG_LINE_MAX) {
        const uint16_t code = s_acqLog[s_logPos];
        const uint8_t  fl   = s_logFl[s_logPos];
        const uint8_t  ch   = fl & 7u;
        const uint8_t  st   = (uint8_t)((fl >> 4) & 3u);
        char           t[CFG_FIXED_WIDTH], v[CFG_FIXED_WIDTH], q[24];
        const uint32_t uv = uvOfCode(code);
        if (st == kDrop) {
            Fmt::format(q, sizeof(q), "drop");
        } else if (st == kBlank) {
            Fmt::format(q, sizeof(q), "blank");
        } else {
            char p[24];
            physical(p, sizeof(p), ch, (int64_t)uv * 1000, true);
            Fmt::format(q, sizeof(q), "%s", p);
        }
        Debug::printf("  %4lu %10s us  IN%u %5u  %s V  %s\r\n", (unsigned long)s_logPos,
                      Debug::fixed(t, sizeof(t), (int32_t)(s_logPos * s_logStep * kFrameNs), 3), ch, code,
                      Debug::fixed(v, sizeof(v), (int32_t)uv, 6), q);
        lines++;
        if (++s_logPos >= s_logN) {
            s_logN = 0u;
            Debug::printf("  log end\r\n");
        }
    }
}

void logTask()
{
    if (s_nzMs != 0u && msSince(s_nzT0) >= s_nzMs) {
        noisePrint();
    }
    if (s_logN != 0u) {
        logLines();
    }
}

}  // namespace

/* ---------------------------------------------------------------- interrupts */

/* TX DMA (DMA1 ch7): half-ring count for the absolute frame number; error stops the acquisition from task(). */
extern "C" void DMA1_Channel7_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel7_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kTx);
    const uint32_t f  = DMA1->INTFR;
    const uint32_t ht = 4u << ((kTx - 1u) * 4u);
    DMA1->INTFCR      = f & Dma::all(kTx);
    if (f & (ht | Dma::tcif(kTx))) {
        s_txHalves = s_txHalves + ((f & ht) ? 1u : 0u) + ((f & Dma::tcif(kTx)) ? 1u : 0u);
    }
    if (f & Dma::teif(kTx)) {
        s_dmaErr = 1u;
    }
}

/* RX DMA (DMA1 ch8): only its error. */
extern "C" void DMA1_Channel8_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel8_IRQHandler(void)
{
    const uint32_t f = DMA1->INTFR;
    DMA1->INTFCR     = f & Dma::all(kRx);
    if (f & Dma::teif(kRx)) {
        s_dmaErr = 2u;
    }
}

/* TIM10 CH1: the samples of the new range are in (blankFor): the copy starts and the limit counts. */
/* The plan after a range change, one step each time, so the other interrupts get their turn between. */
extern "C" void SW_Handler(void) PA_IRQ;
extern "C" void SW_Handler(void)
{
    const PassMeter::Scope m(PassMeter::kPlan);
    Crit c;
    if (!s_plan) {
        return;
    }
    const uint32_t t = txAbsLocked();
    fillLocked(t, CFG_ACQ_FILL_STEP);
    if (before(s_fill.to, t + CFG_ACQ_FILL_LOW)) {   /* the rest is the main loop's: another range change throws it away */
        NVIC_SetPendingIRQ(Software_IRQn);
    }
}

/* Every ms: the main loop is so late that the plan runs out before it comes again. A pass of a big voltage step takes 5 to 6.6 ms; without
 * this the ADC then took the plan of the last lap, a range that is off: 0.7 ms without a value [V] 12-28. */
extern "C" void paPlanTick()
{
    if (s_plan) {
        Crit c;
        if (before(s_fill.to, txAbsLocked() + CFG_ACQ_FILL_LOW)) {
            NVIC_SetPendingIRQ(Software_IRQn);
        }
    }
}

extern "C" void TIM10_IRQHandler(void) PA_IRQ;
extern "C" void TIM10_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kNew);
    TIM10->INTFR = (uint16_t)~TIM_CC1IF;
    if (s_parkWait) {
        pauseStart();   /* no range change came: the DAC write goes now */
        return;
    }
    if (s_wSecond) {   /* the second current sample after a DAC pause */
        s_wSecond = false;
        if (s_wOn && !s_wBlank && s_wPair) {
            const uint16_t w[4] = {s_acqRx[s_wFirst & kMask], s_acqRx[(s_wFirst + 2u) & kMask], 0u, 0u};
            s_wPair(w, Acq::kAfterPause);
        }
        return;
    }
    if (!s_wOn || !s_wBlank || (s_state != St::Run && s_state != St::Probe)) {
        return;   /* in a DAC pause: onDacDone() blanks again */
    }
    if (s_wAfter) {
        const uint32_t d = (TIM9->CNT_32 + CFG_ACQ_PERIOD_CNT - TIM4->CNT_32) % CFG_ACQ_PERIOD_CNT;
        s_phaseBad += d > CFG_ACQ_REQ_GUARD_CNT && d < CFG_ACQ_PERIOD_CNT - CFG_ACQ_REQ_GUARD_CNT ? 1u : 0u;
    }
    s_wBlank = false;
    windowStart();
    RangeTrip::clearSample();   /* a last copy can land after copyStop() */
    if (s_wLimit != Acq::kNoTrip) {
        RangeTrip::arm();
    }
    copyStart();
    if (s_wLimit != Acq::kNoTrip) {
        RangeTrip::limit(s_wLimit);
    }
    uint32_t d;
    if (s_wAfter && before(s_wFirst, rxAbsLocked(d))) {   /* the first sample is in: used now, not with the next one */
        const uint16_t code = s_acqRx[s_wFirst & kMask];
        if (code > s_wLimit) {
            RangeTrip::sample(code);
        } else if (s_wPair) {
            s_wSecond           = true;
            TIM10->CH1CVR_32    = TIM10->CNT_32 + 2u;
            const uint16_t w[4] = {0u, code, 0u, 0u};
            s_wPair(w, Acq::kAfterPause);   /* may change the range: watch() then sets TIM10 CH1 anew */
        }
    }
    s_wAfter = false;
}

/* The copy reached the end of the ring: the next round starts at the beginning. */
extern "C" void DMA2_Channel5_IRQHandler(void) PA_IRQ;
extern "C" void DMA2_Channel5_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kRing);
    DMA2->INTFCR = Dma2::all(kTrip);
    if (s_wOn && !s_wBlank) {
        copyStart();
    }
}

/* Two more current samples are in the window: the way down is decided here, nothing polls it. */
extern "C" void DMA2_Channel6_IRQHandler(void) PA_IRQ;
extern "C" void DMA2_Channel6_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kPair);
    const uint32_t f = DMA2->INTFR;
    DMA2->INTFCR     = f & Dma2::all(kWindow);
    /* The next entry to copy is two or more ahead of the samples: the last copies were a round old, 16 ms. A 10 mV rise at 12 V went to MID
     * again for that, 1 of 300, and a load would be seen 16 ms late [V] 12-29 */
    const uint32_t next = 0u - 2u * Dma2::ch(kTrip)->CNTR;
    if (s_wOn && !s_wBlank && ((next - 2u - rxPos()) & kMask) < kN / 2u) {
        s_tripEarly++;
        copyStart();
        windowStart();
        return;
    }
    if (s_wOn && !s_wBlank && s_wPair) {
        const uint16_t w[4] = {s_window[0], s_window[1], s_window[2], s_window[3]};
        s_wPair(w, (f & Dma2::tcif(kWindow)) != 0u ? 1u : 0u);
    }
}

/* The frame of this period is the last one: TIM4 and the trip's TIM12 stop by themselves at their next update, so how
 * late the interrupt came does not matter. Before, it had to come in the first 530 ns of a period: code in flash holds
 * an interrupt longer, so it was tried up to 60 times, and each try threw that code's flash read away: the main loop
 * stood still for 13 ms [V] 12-23. Only on a current frame with a current one before it: no voltage reading is
 * lost. false = not in this period. */
bool stopAfterThis()
{
    Crit           c;
    const uint32_t cnt = TIM9->CNT_32;
    const uint32_t p   = TIM10->CNT_32;
    const uint32_t t   = txPos();
    if (cnt > CFG_ACQ_PERIOD_CNT - CFG_ACQ_NS_CNT(80u)) {
        return false;   /* the period ends */
    }
    /* Which frame is this period's: from the DMA's count, but right at the request that is moving. There from the periods
     * gone since the last time it was clear. Before, a try there was refused, and one on an odd frame too: tries exactly two
     * periods apart then never hit, 46 of them a DAC write, and the main loop stood still for 33 ms [V] 12-23. */
    const bool moving = cnt + CFG_ACQ_NS_CNT(40u) > CFG_ACQ_REQ_CNT && cnt < CFG_ACQ_REQ_CNT + CFG_ACQ_NS_CNT(100u);
    if (!moving) {
        s_frameOff = (cnt < CFG_ACQ_REQ_CNT ? t : t - 1u) - p;
    }
    const uint32_t f = p + s_frameOff;
    /* after 4 tries anywhere: one voltage reading may be lost, but tries in step with the frame order must not go on */
    if (++s_stopTry <= 4u && (s_acqTx[f & kMask] != s_wordI || s_acqTx[(f - 1u) & kMask] != s_wordI)) {
        return false;
    }
    TIM4->CTLR1  = TIM_CEN | TIM_OPM;
    TIM12->CTLR1 = (uint16_t)(TIM12->CTLR1 | TIM_OPM);   /* a stopped one stays stopped */
    s_pauseP0    = TIM10->CNT_32 + 1u;
    s_stopDue    = true;
    return true;
}

/* TIM9 update, only while a DAC write waits: one period after the frames stopped, the last frame is done. */
extern "C" void TIM9_IRQHandler(void) PA_IRQ;
extern "C" void TIM9_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kSlot);
    TIM9->INTFR = (uint16_t)~TIM_UIF;
    if (s_slotWait) {
        Crit c;
        if (SlotLogic::writeMayStart(s_wOn, s_wBlank) && DacSlot::tryStart()) {
            s_slotWait = false;
            TIM9->DMAINTENR &= (uint16_t)~TIM_UIE;
        }
        return;
    }
    if (s_state != St::PauseReq) {
        TIM9->DMAINTENR &= (uint16_t)~TIM_UIE;
        return;
    }
    if (TIM4->CTLR1 & TIM_CEN) {
        if (!s_pauseNow && s_pauseFrom == St::Run && changeDue()) {   /* the last sample before the pause asks for it */
            TIM9->DMAINTENR &= (uint16_t)~TIM_UIE;
            s_state = St::Run;
            parkWait();
            return;
        }
        if (CFG_ACQ_FIVE && s_pauseFrom == St::Run) {
            if (TIM4->CTLR1 & TIM_OPM) {
                return;   /* the last frame runs */
            }
            const uint32_t t = txPos();
            if (!earlyInPeriod() || s_acqTx[(t - 1u) & kMask] != s_wordI || s_acqTx[(t - 2u) & kMask] != s_wordI) {
                stopAfterThis();   /* or the next period: at most a few */
                return;
            }
            /* on time, two plain current samples behind it: stopped at once, the shortest pause */
        }
        if (!earlyInPeriod()) {   /* right before framesOff(): the guard is 100 ns, nothing fits between them */
            return;
        }
        s_pauseP0 = TIM10->CNT_32;
        s_stopDue = true;
    }
    if (s_stopDue) {
        s_stopDue = false;
        framesOff();   /* no frame in this period */
        if (s_wOn && !s_wBlank && RangeTrip::forcedOrHigh()) {   /* low: a trip is in, its interrupt comes next */
            copyStop();   /* no samples while the DAC has the bus; onDacDone() starts it again */
            s_wBlank = true;
            RangeTrip::force(true);
        }
        cnvHigh();     /* the last one ended before this update: TPC51701 deselected, SDO off, for the DAC frame */
        step(0u);
    }
    if (txPos() != rxPos() || (SPI2->STATR & SPI_STATR_BSY)) {
        return;   /* a frame still in flight (late interrupt): next period */
    }
    TIM9->DMAINTENR &= (uint16_t)~TIM_UIE;
    muxSet(kRx, CFG_DMAMUX_PARK);   /* the DAC frame's RX bytes go to Spi2's own channel */
    s_state = St::Paused;
    if (!Spi2::parked()) {
        onDacDone();   /* nothing to send: frames on again */
        return;
    }
    Spi2::runParked(onDacDone);
    step(1u);
}

/* ---------------------------------------------------------------- public */

namespace Acq {

PA_COLD Ladder::Status begin()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_TIM9 | RCC_HB2Periph_TIM10, ENABLE);
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM4, ENABLE);
    RCC_HBPeriphClockCmd(RCC_HBPeriph_DMA1, ENABLE);
    TIM9->CTLR1     = 0u;
    TIM9->DMAINTENR = 0u;
    TIM10->CTLR1    = 0u;
    Dma::stop(kTx);
    Dma::stop(kRx);
    muxSet(kTx, CFG_DMAMUX_PARK);
    muxSet(kRx, CFG_DMAMUX_PARK);
    DMA1->INTFCR = Dma::all(kTx) | Dma::all(kRx);
    NVIC_EnableIRQ(TIM9_IRQn);
    /* F20: TIM12 CH1 asks for one copy every 2 frames. MSIZE 32, PSIZE 16: the even frame of each ring pair goes out,
     * the voltage frame beside it does not (RM Table 10-1, 32 to 16: the low half). */
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_TIM12, ENABLE);
    TIM12->CTLR1     = 0u;
    TIM12->DMAINTENR = 0u;
    TIM12->PSC       = 0u;
    TIM12->ATRLR_32  = kPair - 1u;
    TIM12->CH1CVR_32 = kPair - 1u;
    TIM12->SWEVGR    = TIM_UG;
    Dma2::setup(kTrip, CFG_DMAREQ_TIM12_CH1, RangeTrip::sampleReg(), true, false, 2u, DMA_Priority_VeryHigh);
    Dma2::ch(kTrip)->CFGR = (Dma2::ch(kTrip)->CFGR & ~DMA_CFGR1_MSIZE) | DMA_CFGR1_MSIZE_1 | DMA_CFGR1_TCIE;
    NVIC_EnableIRQ(DMA2_Channel5_IRQn);
    TIM12->CH2CVR_32 = CFG_ACQ_NS_CNT(CFG_SOFT_WINDOW_NS);
    Dma2::setup(kWindow, CFG_DMAREQ_TIM12_CH2, RangeTrip::sampleReg(), false, true, 2u, DMA_Priority_High);
    Dma2::ch(kWindow)->CFGR |= DMA_CFGR1_TCIE | DMA_CFGR1_HTIE;
    Dma2::go(kWindow, s_window, 4u);   /* asked by TIM12 only while copies run */
    NVIC_EnableIRQ(DMA2_Channel6_IRQn);
    /* CC1 stays enabled for good: Logic rewrites this register in task(), a change from an interrupt could be lost */
    TIM10->DMAINTENR = (uint16_t)(TIM10->DMAINTENR | TIM_CC1IE);
    NVIC_EnableIRQ(TIM10_IRQn);
    NVIC_SetPriority(Software_IRQn, 0xE0u);   /* after every other one */
    NVIC_EnableIRQ(Software_IRQn);
    NVIC_EnableIRQ(Dma::irq(kTx));
    NVIC_EnableIRQ(Dma::irq(kRx));
    s_state = St::Off;
    return Ladder::OK;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    const bool clk = (RCC->HB2PCENR & (RCC_HB2Periph_TIM9 | RCC_HB2Periph_TIM10)) == (RCC_HB2Periph_TIM9 | RCC_HB2Periph_TIM10);
    if (!clk || (RCC->CFGR0 & CFG_RCC_PPRE2_DIV_BIT) != 0u) {
        Fmt::format(detail, n, "TIM9/TIM10 clk %u, PPRE2 %s", clk, (RCC->CFGR0 & CFG_RCC_PPRE2_DIV_BIT) ? "divides" : "ok");
        return Ladder::FAIL;
    }
    if (s_state == St::Off) {
        if (muxGet(kTx) != CFG_DMAMUX_PARK || muxGet(kRx) != CFG_DMAMUX_PARK) {
            Fmt::format(detail, n, "DMA1 ch%u/ch%u mux not parked", kTx, kRx);
            return Ladder::FAIL;
        }
        Fmt::format(detail, n, "idle, %lu SPS on TIM9, DMA1 ch%u/ch%u", (unsigned long)CFG_ACQ_SPS, kTx, kRx);
        return Ladder::OK;
    }
    Fmt::format(detail, n, "%s, %lu frames, lag %u", kStName[(uint8_t)s_state], (unsigned long)s_rd, s_lag);
    return s_faulted ? Ladder::WARN : Ladder::OK;
}

/* A DAC write in the slot starts within some us. With TIM9 dead it never does: no set voltage goes out, and the network, whose
 * frames take turns with the writes, stands still too. The stream stops, told as acq 8, and the next reader starts a new one. */
static bool slotStuck()
{
    static uint32_t s_sinceMs, s_writes;
    const uint32_t  n = DacSlot::stats().writes;
    if (!Spi2::inSlot() || n != s_writes) {
        s_writes  = n;
        s_sinceMs = millis();
        return false;
    }
    if (msSince(s_sinceMs) < CFG_SLOT_STUCK_MS) {
        return false;
    }
    abortWith(8u, "a DAC write never started");
    return true;
}

void task()
{
    const bool on = SourceEnable::cosOn();
    if (on != s_cosSeen) {   /* LDO on: every sample counts for the range, OVP and the short guard from here */
        s_cosSeen = on;
        if (on) {
            (void)start();
        }
    }
    switch (s_state) {
    case St::Wait:
        if (msSince(s_startMs) > CFG_ACQ_START_TIMEOUT_MS) {
            s_state = St::Off;
            Debug::printf("  acq not started: SPI2 or the TPC51701 stayed busy\r\n");
        } else if (Adc51701::idle()) {
            Crit c;   /* a ramp step (TIM2) must not park a DAC write before the state says who sends it */
            if (Spi2::lend(onPark, PIN_ADC_CONVERSION)) {
                hwStart();
                s_state = St::Probe;
            }
        }
        break;
    case St::Probe:
    case St::Run:
    case St::PauseReq:
    case St::Paused:
        checks();
        if (!running()) {   /* stopped, or stopped and waiting to begin again */
            break;
        }
        if (s_state == St::Probe && msSince(s_startMs) > CFG_ACQ_START_TIMEOUT_MS * 2u) {
            abortWith(6u, "lag probe got no data");
            break;
        }
        if (s_state == St::Run && s_slotUse != DacSlot::on() && !Spi2::busy()) {   /* no write in the old way or in the slot */
            slotSet(s_slotUse);
        }
        if (slotStuck()) {
            break;
        }
        if (s_plan) {
            produce();
        }
        consume();
        if (!running()) {
            break;
        }
        requestTimeout();
        if (s_stopReq && s_state == St::Run) {
            s_stopReq = false;
            beginStop();
        }
        break;
    case St::Stopping: {
        const bool drained = txPos() == rxPos() && !(SPI2->STATR & SPI_STATR_BSY);
        if (drained || usSince(s_stopUs) > CFG_ACQ_PAUSE_MAX_US) {
            uint32_t d;
            uint32_t rx;
            {
                Crit c;
                rx = rxAbsLocked(d);
            }
            if (d <= 1u && s_plan) {
                const uint32_t end = DacSlot::on() ? s_sure.to : rx;
                for (uint32_t i = s_rd; i != end && end - i <= CFG_ACQ_PASS_MAX; i++) {
                    process(i);   /* the last frames, for 'acq stats' and 'log' */
                }
                s_rd = rx;
            }
            teardown(true);
            Debug::printf("  acq stopped\r\n");
        }
        break;
    }
    default:
        break;
    }
    logTask();
}

static bool s_rest;

bool start()
{
    if (s_state != St::Off || s_rest || !Adc51701::up()) {
        return false;
    }
    s_startMs = millis();
    s_state   = St::Wait;
    return true;
}

void stop()
{
    const St st = s_state;
    if (st == St::Wait) {
        s_state = St::Off;
    } else if (st == St::Probe) {
        beginStop();
    } else if (st != St::Off && st != St::Stopping) {
        s_stopReq = true;   /* from Run, after a pause in progress */
    }
}

PA_COLD void dead()
{
    if (running()) {
        abortWith(8u, "no samples");
    }
}

bool running()
{
    const St st = s_state;
    return st == St::Probe || st == St::Run || st == St::PauseReq || st == St::Paused;
}

bool owns() { return s_state != St::Off; }

PA_COLD bool rest(bool on)
{
    if (on && !s_rest) {
        stop();
    }
    s_rest = on;
    return s_state == St::Off;
}

bool read(uint8_t ch, Adc51701::DoneFn done, void *ctx)
{
    if (!running() || s_req.active || ch >= CFG_ADC_CHANNELS) {
        return false;
    }
    uint32_t tx;
    {
        Crit c;
        tx = txAbsLocked();
    }
    s_req.ch        = ch;
    s_req.done      = done;
    s_req.ctx       = ctx;
    s_req.after     = tx + 1u;   /* converted after this call */
    s_req.t0        = micros();
    s_req.auxPlaced = false;
    s_req.active    = true;
    return true;
}

PA_COLD void keepTrip()
{
    if (!running() || s_logN != 0u || s_rd < CFG_ACQ_LOG_MAX * CFG_ACQ_TRIP_STRIDE) {
        return;
    }
    logKeep(s_rd - CFG_ACQ_LOG_MAX * CFG_ACQ_TRIP_STRIDE, CFG_ACQ_LOG_MAX, CFG_ACQ_TRIP_STRIDE);
    s_tripN = CFG_ACQ_LOG_MAX;
}

bool readBusy() { return s_req.active || !running(); }

void auxInCurrentSlot(bool on) { s_auxEven = on; }

void takeStep(Sum (&s)[4], Ends (&e)[4])
{
    memcpy(s, s_step, sizeof(s_step));
    memcpy(e, s_ends, sizeof(s_ends));
    for (uint8_t i = 0; i < 4u; i++) {
        s_charge[i].n += s_step[i].n - s_chargeAt[i].n;
        s_charge[i].sum += s_step[i].sum - s_chargeAt[i].sum;
        s_chargeAt[i] = {0u, 0u};
        s_ends[i]     = kNoEnds;
    }
    memset(s_step, 0, sizeof(s_step));
}

void totals(uint8_t ch, uint32_t &n, int64_t &sum, uint64_t &sum2)
{
    const Stat &s = s_stat[ch];
    n    = s.n;
    sum  = s.sum;
    sum2 = s.sum2;
}

PA_COLD void takeCharge(Sum (&s)[4])
{
    for (uint8_t i = 0; i < 4u; i++) {   /* whole numbers modulo 2^32: right as long as the difference fits */
        s[i].n        = s_charge[i].n + s_step[i].n - s_chargeAt[i].n;
        s[i].sum      = s_charge[i].sum + s_step[i].sum - s_chargeAt[i].sum;
        s_charge[i]   = {0u, 0u};
        s_chargeAt[i] = s_step[i];
    }
}

bool takeCurrent(int32_t &ua, int32_t &na)
{
    if (s_curN == 0u) {
        return false;
    }
    /* every pass: 32-bit division only */
    uint64_t mag = (uint64_t)(s_curSumNa < 0 ? -s_curSumNa : s_curSumNa);
    uint32_t sh  = 0u;
    while ((mag >> 32) != 0u) {
        mag >>= 4;
        sh += 4u;
    }
    const uint32_t m = ((uint32_t)mag / s_curN) << sh;
    const int32_t  v = (int32_t)(m / 1000u), w = m > 2147483647u ? 2147483647 : (int32_t)m;
    ua         = s_curSumNa < 0 ? -v : v;
    na         = s_curSumNa < 0 ? -w : w;
    s_curSumNa = 0;
    s_curN     = 0u;
    return true;
}

bool takeOut(uint16_t &high, uint16_t &last)
{
    if (s_outN == 0u) {
        return false;
    }
    high    = s_outHi;
    last    = s_outLast;
    s_outN  = 0u;
    s_outHi = 0u;
    return true;
}

bool watch(uint16_t limit, void (*over)(), void (*pair)(const uint16_t *, uint8_t), bool (*due)(uint16_t))
{
    if (!s_plan || s_state == St::Stopping || (s_lag & 1u) != 0u || !RangeTrip::ok()) {
        return false;   /* an odd lag would put the current samples in the odd frames */
    }
    Crit c;
    copyStop();
    s_wOver  = over;
    s_wPair  = pair;
    s_wDue   = due;
    s_wSecond = false;
    s_wAfter  = false;
    s_wNew    = txAbsLocked() + CFG_ACQ_SWITCH_GUARD + s_lag + 1u;
    s_wLimit = limit;
    s_wOn    = true;
    blankFor(CFG_ACQ_SWITCH_GUARD + s_lag + 2u);   /* until then the ring still holds the old channel */
    RangeTrip::edgeOff();   /* from the range before this one */
    if (s_parkWait) {
        pauseStart();   /* the DAC write that waited for this; onDacDone() blanks again */
    }
    return true;
}

void watchLimit(uint16_t limit)
{
    Crit c;
    s_wLimit = limit;
    if (s_wOn && !s_wBlank) {
        RangeTrip::limit(limit);
    }
}

void unwatch() { watchEnd(false); }
bool watching() { return s_wOn; }

/* Only another amplifier, no pin: nothing to wait for. Unwatched. */
void readAs(uint8_t to)
{
    const RangeCmp::Range r = (RangeCmp::Range)to;
    Crit                  c;
    if (r == s_readAs) {
        return;
    }
    s_readAs = r;
    if (s_plan) {
        s_aim   = physRange();
        s_aimUs = micros() - (CFG_GATE_OFF_LOW_US + CFG_GATE_OFF_MID_US);   /* no gate moved: gateOff() at once */
    }
    rangeChanged();
}

PA_COLD void pumpPhase(uint32_t ns)
{
    s_pumpPhase = CFG_ACQ_NS_CNT(ns);
    if (running()) {
        lockPump();
    }
}

void tripped()
{
    if (s_wOn) {   /* the pin may be high again: MID took over, the next LOW sample is under the limit. Left out for that, 6 of 100 rises read LOW
                    * for 0.2 ms with 20 mA in MID, and 4 of them went to HIGH [V] 12-29 */
        watchEnd(true);
    }
}

Mark s_pinMark;

void markPins()
{
    uint32_t d;
    Mark    &m = s_pinMark;
    Crit     c;
    m.cnt    = TIM9->CNT_32;
    m.resume = s_lastResume;
    m.pause  = s_lastPause;
    m.frame = rxAbsLocked(d);
    if (m.cnt >= CFG_ACQ_REQ_CNT + CFG_ACQ_DMA_LAT_CNT + kFrameCnt / 2u && d == 0u) {
        m.frame--;   /* this period's frame is in already */
    }
}
Mark mark() { return s_pinMark; }
uint16_t codeAt(uint32_t frame) { return s_acqRx[frame & kMask]; }
uint8_t  channelAt(uint32_t frame) { return s_acqFlags[frame & kMask] & 7u; }
uint32_t doneTo() { return s_rd; }
uint32_t place()
{
    uint32_t d;
    Crit     c;
    return rxAbsLocked(d);
}

/* Newest first. The CFG word sent s_lag frames earlier names the channel; not one after a 24 V read or near a DAC pause. */
bool outNewest(uint32_t &codes16)
{
    static_assert(16u % CFG_CC_VOLTS == 0u, "whole sixteenths");
    constexpr uint32_t kBack = (CFG_ACQ_FIVE ? 6u : 3u) * CFG_CC_VOLTS;
    static_assert(kBack >= SlotOrder::span(CFG_CC_VOLTS), "that many OUT+ samples in reach");
    if (s_state != St::Run) {
        return false;
    }
    uint32_t rx, d, sum = 0u, n = 0u;
    {
        Crit c;
        rx = rxAbsLocked(d);
    }
    if (s_pauses != 0u && rx - s_lastResume < kBack + 1u) {
        return false;
    }
    for (uint32_t k = 2u; k <= kBack + 1u; k++) {   /* not the very newest: the DMA counts it before the word is in the RAM */
        const uint32_t i = rx - k;
        if (chOf(s_acqTx[(i - s_lag) & kMask]) == CFG_ADC_CH_LDO_VOLT && chOf(s_acqTx[(i - s_lag - 1u) & kMask]) != CFG_ADC_CH_PSU) {
            sum += s_acqRx[i & kMask];
            if (++n == CFG_CC_VOLTS) {
                codes16 = sum * (16u / CFG_CC_VOLTS);
                return true;
            }
        }
    }
    return false;
}

bool ampsNewest(uint32_t &codes16, bool &mid)
{
    constexpr uint32_t kN = 4u, kBack = 12u;
    if (s_state != St::Run || s_range == RangeCmp::Range::Low) {
        return false;
    }
    uint32_t rx, d, sum = 0u, n = 0u;
    {
        Crit c;
        rx = rxAbsLocked(d);
    }
    if (s_pauses != 0u && rx - s_lastResume < kBack + 1u) {
        return false;
    }
    mid              = s_range == RangeCmp::Range::Mid;
    const uint8_t ch = chFor(s_range);
    for (uint32_t k = 2u; k <= kBack + 1u; k++) {
        const uint32_t i = rx - k;
        if (chOf(s_acqTx[(i - s_lag) & kMask]) == ch) {
            sum += s_acqRx[i & kMask];
            if (++n == kN) {
                codes16 = sum * (16u / kN);
                return true;
            }
        }
    }
    return false;
}

bool rangeRead(uint8_t &r)
{
    r = (uint8_t)s_range;
    return s_plan;
}

bool settling() { return s_plan && chFor(s_aim) < chFor(s_range); }

bool gateOff()
{
    const bool low = s_aim == RangeCmp::Range::Low;
    return usSince(s_aimUs) >= (Gates::fast() ? (low ? CFG_FAST_OFF_LOW_US : CFG_FAST_OFF_MID_US) : low ? CFG_GATE_OFF_LOW_US : CFG_GATE_OFF_MID_US);
}

void rangeChanged()
{
    if (!s_plan) {
        return;
    }
    Crit                  c;   /* first: a trip between the pins and here would leave the old range */
    const RangeCmp::Range r = physRange();
    if (!s_plan) {
        return;
    }
    if (r != s_aim) {
        s_aim   = r;
        s_aimUs = micros();
    }
    if (r == s_range || (settling() && (s_wOn || !gateOff()))) {
        return;   /* a finer shunt still bypassed: the coarser one is read. With a trip armed RangeCmp makes the change */
    }
    s_range           = r;
    const uint32_t tx = txAbsLocked();
    const uint32_t h  = s_epHead;
    if (h - s_epTail < CFG_ACQ_EPOCHS) {
        s_ep[h & (CFG_ACQ_EPOCHS - 1u)] = {tx, r};
        s_epHead                         = h + 1u;
    } else {
        s_ep[(h - 1u) & (CFG_ACQ_EPOCHS - 1u)] = {tx, r};   /* full: the newest wins */
        s_epFull++;
    }
    const uint8_t ch = chFor(r);
    if (ch != s_iCh) {
        s_iCh   = ch;
        s_wordI = wordFor(ch);
        if (before(tx + CFG_ACQ_FILL_NEAR, s_fill.to)) {
            s_fill.to = tx + CFG_ACQ_FILL_NEAR;   /* SW_Handler plans CFG_ACQ_FILL_LOW anew: a loop pass may come too late [V] 26.129 */
            NVIC_SetPendingIRQ(Software_IRQn);
        }
        for (uint32_t f = tx + CFG_ACQ_SWITCH_GUARD; before(f, s_fill.to); f++) {
            if (chOf(s_acqTx[f & kMask]) <= CFG_ADC_CH_SHUNT_20MR) {
                s_acqTx[f & kMask] = s_wordI;   /* the unsent current frames: the new channel */
            }
        }
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"acq", "acq start|stop|status|stats|noise <ms>", cmdAcq},
    {"log", "log <n> | trip: samples", cmdLog},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

/* S16: the stream as the USB data path sees it, zero copy. Frames [from, done) of run 'run' are in both rings,
 * processed, until the RX DMA reaches frame + CFG_ACQ_RING. */
void view(View &v)
{
    uint32_t d;
    Crit     c;
    v.on    = s_plan && s_state != St::Off;
    v.run   = s_runId;
    v.from  = s_contFrom;
    v.done  = s_rd;
    v.dma   = v.on ? rxAbsLocked(d) : s_rd;
    v.drops = s_drops;
    v.range = (uint8_t)s_range;
    v.lag   = (uint8_t)(s_lag | (ChargePump::rangeNow() != ChargePump::Range::Auto ? CFG_ACQ_LAG_FIXED : 0u));
}
bool nextFrame(uint32_t &f, uint32_t &run)
{
    f   = txAbsLocked();
    run = s_runId;
    return s_state != St::Off && (TIM4->CTLR1 & TIM_CEN) != 0u && earlyInPeriod();
}
uint32_t        runId() { return s_runId; }
const uint16_t *codeRing() { return s_acqRx; }
const uint8_t  *flagRing() { return s_acqFlags; }

}  // namespace Acq
