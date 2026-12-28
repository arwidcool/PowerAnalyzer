#if defined(CH32H417) && defined(Core_V5F)

#include "board/DacSlot.h"
#include "board/Eth.h"
#include "board/Usb.h"
#include "board/SlotLogic.h"

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Dma_h417.h"

namespace {

constexpr uint8_t  kTx = CFG_DMA_SPI2_TX_CH, kCtl = CFG_DMA_SPI2_RX_CH;
constexpr uint16_t kOcMask = TIM_OC4M | TIM_OC4PE;
constexpr uint16_t kOcHigh = (uint16_t)((5u << 12) | TIM_OC4PE);   /* forced high */
constexpr uint16_t kOcFall = (uint16_t)((2u << 12) | TIM_OC4PE);   /* low at the match, stays low */
constexpr uint16_t kSpe = SPI_CTLR1_SPE;

uint16_t s_t[7] = {CFG_SLOT_START_CNT, CFG_SLOT_CTL_CNT, CFG_SLOT_BYTE_CNT, CFG_SLOT_ROUND_CNT, CFG_SLOT_ROUNDS, CFG_SLOT_SYNC_CNT, CFG_SLOT_HW_CNT};
uint16_t s_over[12];
volatile uint16_t s_ctl[12];   /* what ch4 writes to CTLR1 */
uint32_t          s_eth[2];    /* its state at the start and the end of the last write */
inline uint32_t ethState() { return (ETH->DMASR >> 17) & 63u; }   /* TPS, RPS */
volatile uint32_t s_sink;
volatile uint32_t s_zero;
bool              s_on;
DacSlot::Stats    s_st;
uint16_t          s_wait;   /* periods this write has waited */
uint16_t          s_held;   /* ... of them for a frame */
uint32_t          s_opt = CFG_SLOT_FRAME_RULE;
DacSlot::Turns    s_turns;

/* Hardware start: TIM4 asks for the ADC's frames, so its CC4 starts the write at a fixed distance from them. The start by code
 * comes 4 counts apart from write to write [V], in a window of 5. OC4REF goes up at the match and stays: one start only. */
constexpr uint16_t kHwOff = 4u << 12, kHwOnce = 1u << 12;   /* OC4M: forced low, up at the match */
void hw(uint16_t m) { TIM4->CHCTLR2 = (uint16_t)((TIM4->CHCTLR2 & ~(TIM_OC4M | TIM_OC4PE | TIM_CC4S)) | m); }

void oc(uint16_t m) { TIM9->CHCTLR2 = (uint16_t)((TIM9->CHCTLR2 & ~kOcMask) | m); }

/* TIM8 asks ch3 for more than three bytes. Those requests are kept by the DMA and would send at once with the next
 * write: they go into a word nobody reads. */
void drain()
{
    Dma::stop(kTx);
    Dma::ch(kTx)->PADDR = (uint32_t)(uintptr_t)&s_sink;
    Dma::ch(kTx)->CFGR &= ~DMA_CFGR1_MINC;
    Dma::go(kTx, &s_zero, 64u);
}

}  // namespace

namespace DacSlot {

Snap     g_snap[4];
uint32_t g_snapN;

PA_COLD void tune(uint8_t i, uint32_t v)
{
    if (i < 7u) {
        s_t[i] = (uint16_t)v;
    } else if (i == 9u) {
        s_opt   = v;
        s_turns = Turns{};
        Eth::clearTurns();
    } else if (i >= 10u && i < 22u) {
        s_over[i - 10u] = (uint16_t)v;
    }
}

PA_COLD void begin()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_TIM8, ENABLE);
    const uint16_t adc = (uint16_t)(SPI2->CTLR1 | kSpe);
    const uint16_t dac = (uint16_t)((adc & ~(SPI_CTLR1_CPOL | SPI_CTLR1_BR | SPI_CTLR1_DFF)) | SPI_CTLR1_CPHA |
                                    SPI_CTLR1_BIDIMODE | SPI_CTLR1_BIDIOE | (CFG_SLOT_BR << 3));
    for (uint32_t i = 0u; i < s_t[4]; i++) {
        s_ctl[i] = s_over[i] ? s_over[i] : i + 1u < s_t[4] ? dac : adc;
    }
    Dma::setup(kTx, CFG_DMAREQ_TIM8_CH1, &SPI2->DATAR, true, false, DMA_Priority_High, false);   /* under ch4: both waiting, the mode goes first */
    Dma::setup(kCtl, CFG_DMAREQ_TIM8_CH2, &SPI2->CTLR1, true, false, DMA_Priority_VeryHigh, true);
    Dma::ch(kCtl)->CFGR |= DMA_CFGR1_PSIZE_0 | DMA_CFGR1_MSIZE_0;   /* 16 bits */

    TIM8->CTLR1     = TIM_OPM;
    TIM8->PSC       = 0u;
    TIM8->ATRLR     = (uint16_t)(s_t[3] - 1u);
    TIM8->CH1CVR    = s_t[2];
    TIM8->CH2CVR    = s_t[1];
    TIM8->RPTCR     = (uint16_t)(s_t[4] - 1u);
    TIM8->DMAINTENR = 0u;
    TIM8->SWEVGR    = TIM_UG;
    TIM8->INTFR     = 0u;
    TIM8->DMAINTENR = TIM_CC1DE | TIM_CC2DE;
    TIM8->SMCFGR    = 0u;
    hw(kHwOff);
    if (s_t[6] != 0u) {
        TIM4->CH4CVR_32 = CFG_SLOT_FIRE_CNT;
        TIM4->CTLR2     = (uint16_t)((TIM4->CTLR2 & ~TIM_MMS) | (7u << 4));   /* TRGO = OC4REF */
        TIM8->SMCFGR    = 2u << 4;                                           /* ITR2 = TIM4 (RM Table 14-2); the source only with SMS 0 */
        TIM8->SMCFGR    = (2u << 4) | 6u;                                    /* trigger mode */
    }

    TIM9->CH4CVR_32 = 0xFFFFu;   /* over the period: no match */
    oc(kOcHigh);
    TIM9->CCER |= TIM_CC4E;
    pinAlternate(PIN_DAC_SYNCH, CFG_TIM9_CH4_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);
    drain();
    s_st       = Stats{0u, 0u, 0u, 32767, -32768, 0u, 0, 0u, 0u};
    s_wait     = 0u;
    s_on       = true;
}

void halt()
{
    hw(kHwOff);
    TIM8->DMAINTENR = 0u;
    TIM8->CTLR1     = 0u;
    Dma::stop(kTx);
    Dma::stop(kCtl);
    DMA1->INTFCR = Dma::all(kCtl);   /* its interrupt, already waiting, then finds nothing */
    oc(kOcHigh);
}

PA_COLD void end()
{
    if (!s_on) {
        return;
    }
    s_on = false;
    digitalWrite(PIN_DAC_SYNCH, HIGH);
    pinMode(PIN_DAC_SYNCH, OUTPUT);
    TIM9->CCER &= (uint16_t)~TIM_CC4E;
    TIM8->SMCFGR = 0u;
    SPI2->CTLR1 = s_ctl[s_t[4] - 1u];
    Dma::setup(kTx, CFG_DMAREQ_SPI2_TX, &SPI2->DATAR, true, false, DMA_Priority_High, false);
    Dma::setup(kCtl, CFG_DMAREQ_SPI2_RX, &SPI2->DATAR, false, false, DMA_Priority_VeryHigh, true);
    Dma::ch(kCtl)->CFGR |= DMA_CFGR1_TEIE;
}

bool on() { return s_on; }

bool arm(const uint8_t *three)
{
    if (!s_on) {
        return false;
    }
    hw(kHwOff);
    TIM8->CTLR1     = 0u;   /* sent again after a stall: nothing of the first try goes on ... */
    TIM9->CH4CVR_32 = 0xFFFFu;
    oc(kOcHigh);            /* ... and DAC_SYNCH may still be low: without a new fall the DAC takes nothing */
    s_wait = 0u;
    s_held = 0u;
    Dma::stop(kTx);
    Dma::ch(kTx)->PADDR = (uint32_t)(uintptr_t)&SPI2->DATAR;
    Dma::ch(kTx)->CFGR |= DMA_CFGR1_MINC;
    Dma::go(kTx, three, 3u);
    Dma::go(kCtl, s_ctl, s_t[4]);
    return true;
}

bool framesApart() { return (s_opt & 16u) == 0u; }
bool besideFrames() { return (s_opt & 32u) != 0u; }
const Turns &turns() { return s_turns; }

namespace {

/* A frame starts or ends while the write would run: next period. Not for ever: then it goes, and 'acq' shows it. */
inline bool frameNear()
{
    if (!framesApart() || (Eth::writeMayStart() && Usb::writeMayStart())) {
        return false;
    }
    if (s_held >= CFG_SLOT_HOLD_MAX) {
        s_turns.forced += s_held == CFG_SLOT_HOLD_MAX ? 1u : 0u;
        s_held = CFG_SLOT_HOLD_MAX + 1u;
        return false;
    }
    s_turns.held += s_held == 0u ? 1u : 0u;
    s_turns.us++;   /* a period is 1 us */
    s_held++;
    s_turns.most = s_held > s_turns.most ? s_held : s_turns.most;
    return true;
}

}  // namespace

bool tryStart()
{
    const bool     near = frameNear();
    const uint32_t c    = TIM9->CNT_32;   /* after it: looking takes time */
    if (near || c < CFG_SLOT_FROM_CNT || c > CFG_SLOT_TO_CNT) {
        s_st.retries++;
        s_wait++;
        s_st.waitMax = s_wait > s_st.waitMax ? s_wait : s_st.waitMax;
        return false;
    }
    s_eth[0] = ethState();
    s_st.at = (uint16_t)c;
    if (s_t[6] != 0u) {
        const uint32_t t = TIM4->CNT_32;
        TIM8->CTLR1 = TIM_OPM;
        TIM8->CNT   = SlotLogic::fireFrom(s_t[6]);
        hw(kHwOnce);
        const uint32_t n = TIM4->CNT_32;
        if (!SlotLogic::fireSure(t, n, (TIM8->CTLR1 & TIM_CEN) != 0u)) {   /* nothing is asked for before TIM8 reaches 0 */
            hw(kHwOff);
            TIM8->CTLR1 = 0u;
            s_st.offPhase++;
            return false;
        }
        TIM9->CH4CVR_32 = s_t[5];
        oc(kOcFall);
        s_st.writes++;
        s_st.us = micros();
        return true;
    }
    const uint32_t p = TIM9->CNT_32;
    TIM8->CNT   = (uint16_t)(p + CFG_SLOT_LEAD_CNT - s_t[0]);   /* under 0: it reaches 0 at the start count */
    TIM8->CTLR1 = TIM_OPM | TIM_CEN;
    const uint32_t a = TIM9->CNT_32;
    const uint32_t b = TIM8->CNT;
    const int16_t  e = (int16_t)(uint16_t)(b - a + s_t[0]);   /* 0 = right, the read time included */
    s_st.phase = e;
    s_st.phMin = e < s_st.phMin ? e : s_st.phMin;
    s_st.phMax = e > s_st.phMax ? e : s_st.phMax;
    if (!SlotLogic::startRight(e) && b > 0x7FFFu) {   /* the bus was held in between, and nothing is asked for yet */
        TIM8->CTLR1 = 0u;
        s_st.offPhase++;
        return false;
    }
    TIM9->CH4CVR_32 = s_t[5];   /* preloaded: counts from the next period on */
    oc(kOcFall);                /* still high: the match of this period is over (CFG_SLOT_FROM_CNT) */
    s_st.writes++;
    s_st.us = micros();
    return true;
}

uint32_t eth() { return s_eth[0] | s_eth[1] << 8; }

void finish()
{
    s_eth[1] = ethState();
    Snap &n = g_snap[g_snapN++ & 3u];
    n = Snap{SPI2->STATR, SPI2->CTLR1, (uint16_t)TIM9->CNT_32, (uint16_t)Dma::ch(kTx)->CNTR, (uint16_t)Dma::ch(kCtl)->CNTR,
             (uint16_t)Dma::ch(CFG_DMA_ACQ_TX_CH)->CNTR, (uint16_t)Dma::ch(CFG_DMA_ACQ_RX_CH)->CNTR};
    oc(kOcHigh);
    TIM9->CH4CVR_32 = 0xFFFFu;
    hw(kHwOff);
    drain();
}

const Stats &stats() { return s_st; }

}  // namespace DacSlot

#endif
