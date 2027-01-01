#include "pa_irq.h"
#include "board/Ads1115.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/I2c4.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_pins.h"
#include "shared_mailbox.hpp"
#include "pa_cold.h"
#include "pa_age.h"

namespace {

constexpr uint32_t kAdsMaxUv = CFG_ADS_FSR_UV(0u);   /* the largest full scale: bound for include/fixmath.h */

constexpr uint8_t  kRdyBit  = (uint8_t)(PIN_RDY_AD & 15u);
constexpr uint32_t kRdyLine = 1u << kRdyBit;
static_assert(kRdyBit >= 8u, "RDY_AD handler is EXTI15_8");
constexpr uint32_t kTripLine = 1u << CFG_TRIP_EXTI_BIT;
static_assert(CFG_TRIP_EXTI_BIT >= 8u && CFG_TRIP_EXTI_BIT != kRdyBit && CFG_TRIP_EXTI_BIT != (PIN_TE & 15u), "the range trip has its own line");
constexpr uint32_t kTeLine = 1u << (PIN_TE & 15u);
static_assert((PIN_TE & 15u) >= 8u && (PIN_TE & 15u) != kRdyBit, "TE shares EXTI15_8 with RDY_AD, on its own line");

const uint8_t     kPga[4]  = {CFG_ADS_PGA_AIN0, CFG_ADS_PGA_AIN1, CFG_ADS_PGA_AIN2, CFG_ADS_PGA_AIN3};
PA_COLD_DATA const char *const kNet[4]  = {"SENSE_DIV", "OUT_DIV", "SENSE-", "+2.5_VREF"};

enum class St : uint8_t { Off, Init, Idle, Next, Cfg, Conv, Read, SCfg, SCfgW, Stream, SRead, Stop, StopW, StopWait };

/* boot: RDY mode, then read Config, Lo_thresh, Hi_thresh back */
struct Op {
    uint8_t  reg;
    bool     write;
    uint16_t val;
};
PA_COLD_DATA const Op kInit[] = {
    {CFG_ADS_REG_LO, true, CFG_ADS_LO_RDY},
    {CFG_ADS_REG_HI, true, CFG_ADS_HI_RDY},
    {CFG_ADS_REG_CFG, false, 0u},
    {CFG_ADS_REG_LO, false, 0u},
    {CFG_ADS_REG_HI, false, 0u},
};
constexpr uint8_t kInitCount = sizeof(kInit) / sizeof(kInit[0]);

St                s_st = St::Off;
bool              s_up;
bool              s_bootDone;
bool              s_initFail;
uint8_t           s_initIdx;
uint16_t          s_readBack[3];    /* Config, Lo_thresh, Hi_thresh */
uint8_t           s_readIdx;

volatile uint32_t s_teSpikes;       /* interrupt */
bool              s_inFlight;
volatile bool     s_opDone;
volatile bool     s_opOk;
uint8_t           s_opRx[2];
volatile bool     s_rdy;
volatile uint32_t s_rdyUs;          /* the last RDY_AD edge */
uint32_t          s_readUs;         /* ... of the conversion being read */
uint32_t          s_askUs;          /* and when it was asked for */
TapEnd            s_tail;
volatile uint32_t s_rdyEdges;
uint32_t          s_rdyMiss;

uint8_t           s_pending;        /* channels still to convert */
uint8_t           s_ch;
uint32_t          s_t0;             /* conversion start */
uint32_t          s_scanT0;
Ads1115::ScanFn   s_scanFn;
void             *s_scanCtx;
uint32_t          s_scans;
uint32_t          s_scanFails;
bool              s_want;           /* stream s_wantCh whenever no scan runs */
uint8_t           s_wantCh;
uint32_t          s_streamT0;
uint8_t           s_sCh;            /* streaming now */
bool              s_cap;            /* guided calibration has the stream */
uint8_t           s_capCh;
struct MeanAcc {
    int32_t  sum;
    uint32_t n;
};
MeanAcc           s_mean[2];
constexpr uint32_t kMeanMax = 60000u;   /* codes are 15 bit: the sum stays in 31 bits */
uint32_t          s_tStream;        /* last RDY edge seen or stream start */
uint32_t          s_streamN;
uint32_t          s_streamLost;

int16_t           s_code[4];
uint32_t          s_tMs[4];
uint8_t           s_valid;
uint8_t           s_streamed;       /* channels whose last reading came from the stream: another line */

void opDone(bool ok, const uint8_t *rx, uint8_t nr, void *)
{
    if (ok && nr == 2u) {
        s_opRx[0] = rx[0];
        s_opRx[1] = rx[1];
    }
    s_opOk   = ok;
    s_opDone = true;
}

bool startWrite(uint8_t reg, uint16_t val)
{
    const uint8_t tx[3] = {reg, (uint8_t)(val >> 8), (uint8_t)val};
    return I2c4::start(CFG_ADS_ADDR, tx, 3u, 0u, opDone, nullptr);
}

bool startRead(uint8_t reg)
{
    const uint8_t tx[1] = {reg};
    return I2c4::start(CFG_ADS_ADDR, tx, 1u, 2u, opDone, nullptr);
}

bool    streamOn() { return s_want || s_cap; }
uint8_t chWanted() { return s_cap ? s_capCh : s_wantCh; }

uint16_t cfgFor(uint8_t ch)
{
    return (uint16_t)(CFG_ADS_CFG_SINGLE | ((CFG_ADS_MUX_SE + ch) << 12) | ((uint16_t)kPga[ch] << 9));
}

PA_COLD void scanEnd(bool ok)
{
    s_st      = streamOn() ? St::SCfg : St::Idle;
    s_pending = 0u;
    if (!ok) {
        s_scanFails++;
    }
    Ads1115::ScanFn fn = s_scanFn;
    s_scanFn           = nullptr;
    if (fn) {
        fn(ok, s_scanCtx);
    }
}

/* the I2C step that just finished: a scan, the start, the way into and out of the stream */
PA_COLD void afterRare(bool ok)
{
    switch (s_st) {
    case St::Init:
        if (!ok) {
            s_initFail = true;
            s_bootDone = true;
            s_st       = St::Idle;
            return;
        }
        if (!kInit[s_initIdx].write && s_readIdx < 3u) {
            s_readBack[s_readIdx++] = (uint16_t)((s_opRx[0] << 8) | s_opRx[1]);
        }
        if (++s_initIdx >= kInitCount) {
            s_up       = s_readBack[1] == CFG_ADS_LO_RDY && s_readBack[2] == CFG_ADS_HI_RDY;
            s_bootDone = true;
            s_st       = St::Idle;
        }
        return;
    case St::Cfg:
        if (!ok) {
            scanEnd(false);
            return;
        }
        s_t0 = millis();
        s_st = St::Conv;
        return;
    case St::Read:
        if (!ok) {
            scanEnd(false);
            return;
        }
        s_code[s_ch] = (int16_t)((s_opRx[0] << 8) | s_opRx[1]);
        s_tMs[s_ch]  = millis();
        s_valid      = (uint8_t)(s_valid | (1u << s_ch));
        s_streamed   = (uint8_t)(s_streamed & ~(1u << s_ch));
        s_pending    = (uint8_t)(s_pending & ~(1u << s_ch));
        if (s_pending == 0u) {
            s_scans++;
            scanEnd(true);
        } else {
            s_st = St::Next;
        }
        return;
    case St::SCfgW:
        if (!ok) {
            s_want = s_cap = false;
            s_st   = St::Idle;
            return;
        }
        s_tStream  = millis();
        s_streamT0 = s_tStream;
        s_tail.reset(micros());
        s_st       = St::Stream;
        return;
    case St::StopW:
        s_tStream = millis();                           /* stop time */
        s_st      = ok ? St::StopWait : St::Idle;
        return;
    default:
        return;
    }
}

void after(bool ok)
{
    switch (s_st) {
    case St::SRead:
        if (ok) {
            s_code[s_sCh] = (int16_t)((s_opRx[0] << 8) | s_opRx[1]);
            s_tMs[s_sCh]  = millis();
            s_valid       = (uint8_t)(s_valid | (1u << s_sCh));
            s_streamed    = (uint8_t)(s_streamed | (1u << s_sCh));
            for (MeanAcc &m : s_mean) {
                if (m.n < kMeanMax) {
                    m.sum += s_code[s_sCh];
                    m.n++;
                }
            }
            s_streamN++;
            if (s_rdyUs - s_askUs > CFG_ADS_READ_US) {   /* else a conversion ended while this one was read: which of the two it is nobody knows */
                s_tail.add(s_code[s_sCh], s_readUs);
            }
        }
        s_st = St::Stream;
        return;
    default:
        afterRare(ok);
        return;
    }
}

/* start the next I2C step, if its time has come and the bus takes it: the steps that come once a scan or a stream */
PA_COLD void issueRare()
{
    switch (s_st) {
    case St::Init: {
        const Op &o = kInit[s_initIdx];
        s_inFlight  = o.write ? startWrite(o.reg, o.val) : startRead(o.reg);
        return;
    }
    case St::Next: {
        uint8_t ch = 0u;
        for (; ch < 4u; ch++) {
            if (s_pending & (1u << ch)) break;
        }
        s_ch  = ch;
        s_rdy = false;                                  /* the edge we want comes after this write */
        if (startWrite(CFG_ADS_REG_CFG, cfgFor(ch))) {
            s_inFlight = true;
            s_st       = St::Cfg;
        }
        return;
    }
    case St::SCfg:
        if (!streamOn() || s_pending) {
            s_st = St::Idle;
        } else if (startWrite(CFG_ADS_REG_CFG, CFG_ADS_STREAM_CFG(chWanted()))) {
            if (s_sCh != chWanted()) {
                s_sCh     = chWanted();
                s_mean[0] = s_mean[1] = {};
            }
            s_rdy      = false;
            s_inFlight = true;
            s_st       = St::SCfgW;
        }
        return;
    case St::Stop:                                      /* power down: the next conversion is the scan's own */
        if (startWrite(CFG_ADS_REG_CFG, (uint16_t)(CFG_ADS_STREAM_CFG(s_sCh) | CFG_ADS_MODE_SINGLE))) {
            s_inFlight = true;
            s_st       = St::StopW;
        }
        return;
    case St::StopWait:
        /* the stream loaded its tap: that one needs the long wait before a single reading. Any other channel only the end of the conversion */
        if (msSince(s_tStream) >= ((s_pending >> s_sCh & 1u) != 0u ? CFG_ADS_STOP_MS : CFG_ADS_STOP_SHORT_MS)) {
            s_st = s_pending ? St::Next : St::Idle;
        }
        return;
    default:
        return;
    }
}

void issue()
{
    switch (s_st) {
    case St::Idle:
        if (s_pending) {
            s_st = St::Next;                            /* a scan asked for while the stream started or stopped */
        } else if (streamOn() && s_up) {
            s_st = St::SCfg;
        }
        return;
    case St::Stream:
        if (!streamOn() || s_pending || s_sCh != chWanted()) {   /* off, a scan wants the chip, or the other channel */
            s_st = St::Stop;
        } else if (s_rdy) {
            if (startRead(CFG_ADS_REG_CONV)) {
                s_rdy      = false;
                s_readUs   = s_rdyUs;
                s_askUs    = micros();
                s_tStream  = millis();
                s_inFlight = true;
                s_st       = St::SRead;
            }
        } else if (msSince(s_tStream) > CFG_ADS_STREAM_TIMEOUT_MS) {
            s_streamLost++;
            s_want = s_cap = false;
            s_st   = St::Stop;
        }
        return;
    case St::Conv: {
        const bool late = msSince(s_t0) >= CFG_ADS_CONV_TIMEOUT_MS;
        if (!s_rdy && !late) {
            return;
        }
        if (startRead(CFG_ADS_REG_CONV)) {
            if (!s_rdy) {
                s_rdyMiss++;                            /* no RDY_AD edge: read on time instead */
            }
            s_inFlight = true;
            s_st       = St::Read;
        }
        return;
    }
    default:
        issueRare();
        return;
    }
}

PA_COLD void printUv(int32_t uv)
{
    char b[16];
    Debug::printf("%10s V", Debug::fixed(b, sizeof(b), uv, 6));
}

PA_COLD void cmdDone(bool ok, void *)
{
    if (!ok) {
        Debug::printf("  ADS1115 read failed\r\n");
        return;
    }
    for (uint8_t ch = 0u; ch < 4u; ch++) {
        Debug::printf("  AIN%u %-9s", ch, kNet[ch]);
        printUv(Ads1115::uv(ch));
        if (ch < 2u) {
            Debug::printf("  %s", ch == 0u ? "SENSE+" : "OUT+  ");
            printUv(Fix::mulDivS<1000000u, CFG_DIV_OUT_PPM, kAdsMaxUv>(Ads1115::uv(ch)));
        }
        Debug::printf("\r\n");
    }
    const int32_t a = Ads1115::uv(0), b = Ads1115::uv(1);
    const int32_t m = (a > b ? a : b) < 1 ? 1 : (a > b ? a : b);
    const int32_t d = a > b ? a - b : b - a;
    char          p[16];
    Debug::printf("  SENSE_DIV - OUT_DIV %s %%  (RDY misses %lu)\r\n",
                  Debug::fixed(p, sizeof(p), (int32_t)Fix::ratio((uint32_t)d, (uint32_t)m, 5u), 3), (unsigned long)s_rdyMiss);
}

PA_COLD void cmdAds(uint8_t, char **)
{
    if (!s_up) {
        Debug::printf("  ADS1115 down: 'check' for why\r\n");
        return;
    }
    if (!Ads1115::scan(0x0Fu, cmdDone, nullptr)) {
        Debug::printf("  busy, try again\r\n");
    }
}

}  // namespace

extern "C" void EXTI15_8_IRQHandler(void) PA_IRQ;
extern "C" void EXTI15_8_IRQHandler(void)
{
    if (EXTI->INTFR & kTripLine) {   /* F20: TIM1 took MCU_OVERWRITE_MOS low (or we did: then nothing is armed) */
        EXTI->INTFR = kTripLine;
        Acq::tripped();
    }
    if (EXTI->INTFR & kRdyLine) {
        EXTI->INTFR = kRdyLine;
        s_rdyUs = micros();
        s_rdy   = true;
        s_rdyEdges++;
    }
    /* EXTI15_8 is one interrupt for lines 8-15, and an interrupt line belongs to one core (RM 4.7, PFIC_IALLOCR):
     * this one is V5F's, so the display's TE (line 8, set up by V3F before the wake) is counted here for V3F. */
    if (EXTI->INTFR & kTeLine) {
        EXTI->INTFR = kTeLine;
        /* TE stays high for the whole blank, 0.5 ms at least (ILI9488 table 36): already low again is a spike, counted apart */
        if (GPIOD->INDR & kTeLine) {
            g_mailbox.te = g_mailbox.te + 1u;
        } else {
            s_teSpikes = s_teSpikes + 1u;
        }
    }
}

namespace Ads1115 {

PA_COLD Ladder::Status begin()
{
    pinMode(PIN_RDY_AD, INPUT);                         /* open drain on the ADS1115, pull-up on the board */
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_AFIO, ENABLE);
    GPIO_EXTILineConfig((uint8_t)(PIN_RDY_AD >> 4), kRdyBit);
    EXTI->RTENR &= ~kRdyLine;
    EXTI->FTENR |= kRdyLine;                            /* COMP_POL 0: RDY falls at the end of a conversion */
    EXTI->INTFR  = kRdyLine;
    EXTI->INTENR |= kRdyLine;
    NVIC_EnableIRQ(EXTI15_8_IRQn);

    s_initIdx  = 0u;
    s_readIdx  = 0u;
    s_bootDone = false;
    s_initFail = false;
    s_up       = false;
    s_st       = St::Init;
    task();
    return Ladder::WAIT;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    I2c4::task();
    task();
    if (!s_bootDone) {
        Fmt::format(detail, n, "reading thresholds back");
        return Ladder::WAIT;
    }
    if (s_initFail) {
        Fmt::format(detail, n, "no ACK from 0x%02X", CFG_ADS_ADDR);
        return Ladder::FAIL;
    }
    if (!s_up) {
        Fmt::format(detail, n, "thresholds read 0x%04X/0x%04X, want RDY mode", s_readBack[1], s_readBack[2]);
        return Ladder::FAIL;
    }
    if ((EXTI->INTENR & kRdyLine) == 0u || (EXTI->FTENR & kRdyLine) == 0u) {
        Fmt::format(detail, n, "RDY_AD interrupt not armed");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "0x%02X, RDY mode, cfg 0x%04X, %lu scans, %lu RDY misses", CFG_ADS_ADDR, s_readBack[0],
             (unsigned long)s_scans, (unsigned long)s_rdyMiss);
    return (s_rdyMiss || s_scanFails) ? Ladder::WARN : Ladder::OK;
}

void task()
{
    if (s_st == St::Off) {
        return;
    }
    if (s_inFlight) {
        if (!s_opDone) {
            return;                                     /* I2c4 ends every transfer, a timeout included */
        }
        s_inFlight = false;
        s_opDone   = false;
        after(s_opOk);
    }
    if (s_pending && msSince(s_scanT0) > CFG_ADS_SCAN_TIMEOUT_MS) {
        scanEnd(false);                                 /* bus never free */
        return;
    }
    issue();
}

bool scan(uint8_t mask, ScanFn done, void *ctx)
{
    mask &= 0x0Fu;
    /* Taken during a stream read too: with a loop pass longer than the ADS's 1.16 ms period the driver was always in one,
     * and the self-test, refused for 200 ms during a fall, cut the output [V] 26.486 */
    if (!s_up || s_pending || busy() || mask == 0u) {
        return false;
    }
    s_pending = mask;
    s_scanFn  = done;
    s_scanCtx = ctx;
    s_scanT0  = millis();
    if (s_st == St::Idle) {
        s_st = St::Next;
    } else if (s_st == St::Stream) {
        s_st = St::Stop;                                /* a running stream stops first */
    }                                                   /* else its transfer ends first, then issue() sees s_pending */
    return true;
}

bool busy() { return s_st != St::Idle && s_st != St::Stream && s_st != St::SRead && s_st != St::SCfg && s_st != St::SCfgW; }

bool streamStart(uint8_t ch)
{
    if (!s_up) {
        return false;
    }
    s_want   = true;
    s_wantCh = ch & 1u;
    if (s_st == St::Idle) {
        s_st = St::SCfg;
    }
    return true;
}

void streamStop() { s_want = false; }

void     meanReset(Mean m) { s_mean[(uint8_t)m] = {}; }
uint32_t meanN(Mean m) { return s_mean[(uint8_t)m].n; }
PA_COLD int32_t  meanOutUv(Mean m)
{
    static_assert((uint64_t)CFG_ADS_FSR_UV(CFG_ADS_PGA_AIN0) * 1000000u == (uint64_t)CFG_ADS_OUT_UV_STEP * 32768u * CFG_DIV_OUT_PPM, "step at OUT+");
    static_assert(CFG_ADS_PGA_AIN0 == CFG_ADS_PGA_AIN1, "one range for both taps");
    const MeanAcc &a = s_mean[(uint8_t)m];
    const int32_t  n = a.n == 0u ? 1 : (int32_t)a.n;
    return a.sum / n * CFG_ADS_OUT_UV_STEP + a.sum % n * CFG_ADS_OUT_UV_STEP / n;
}
TapEnd  &tail() { return s_tail; }
uint8_t  streamCh() { return s_sCh; }
uint32_t streamMs() { return s_st == St::Stream || s_st == St::SRead ? msSince(s_streamT0) : 0u; }

PA_COLD void captureStart(uint8_t ch)
{
    s_capCh = ch & 1u;
    s_cap   = s_up;
    meanReset(Mean::Cal);
}
PA_COLD void captureEnd() { s_cap = false; }
bool streaming() { return s_want && (s_st == St::Stream || s_st == St::SRead || s_st == St::SCfgW); }
uint32_t streamCount() { return s_streamN; }
uint32_t streamLost() { return s_streamLost; }
bool up() { return s_up; }

PA_COLD int32_t rawUv(uint8_t ch)
{
    ch &= 3u;
    return (int32_t)((int64_t)s_code[ch] * CFG_ADS_FSR_UV(kPga[ch]) / 32768);
}

PA_COLD int32_t uv(uint8_t ch) { return (s_streamed & (1u << (ch & 3u))) != 0u ? Cal::tapUv(ch, rawUv(ch) * 8) / 8 : Cal::adsUv(ch, rawUv(ch)); }

PA_COLD uint32_t teSpikes() { return s_teSpikes; }

uint32_t ageMs(uint8_t ch)
{
    ch &= 3u;
    return (s_valid & (1u << ch)) ? msSince(s_tMs[ch]) : UINT32_MAX;
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"ads", "ads: ADS1115 AIN0-AIN3", cmdAds},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Ads1115
