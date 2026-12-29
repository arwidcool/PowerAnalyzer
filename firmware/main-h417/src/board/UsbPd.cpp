/*
 * board/UsbPd.cpp - USB-C PD sink, 21 or 20 V at 3 A: the CH32H417's own controller. See UsbPd.h. What to say and when is in
 * board/PdPolicy (no registers, host test test/pd_test.cpp). Register sources: RM V1.7 chapter 24 (USBPD),
 * 9.3.2.1 (AFIO_PCFR1 USBPD_CC_HVT), Table 9-10 (CC pins push-pull alternate), DS Table 2-2-17 (PB3/PB4 AF4).
 * Base address and bit names from WCH's ch32h417.h / ch32h417_usbpd.h (USBPD at 0x40024400: the RM memory map
 * row, not the 0x40027000 in RM Table 24-1).
 *
 * Sending is the chip's. Receiving over 120 MHz HCLK is board/PdSoftRx (CFG_PD_SOFT_RX): TIM6 asks DMA2 ch8 or ch4 for the CC port
 * register 3.3 million times a second, each half of the ring is decoded in the DMA interrupt, and the one after a message sends
 * GoodCRC, 28 to 70 us behind it. It runs only while a USB-C plug is in. Up to 120 MHz the chip receives: RX_ACT hands the frame
 * over, TIM6 times GoodCRC, RX_RESET is a Hard Reset. TX_END ends a send either way.
 * task() side: CC attach and detach, the comparator levels, our messages to the PHY, the policy every ms.
 */
#include "pa_irq.h"
#include "board/UsbPd.h"

#include <string.h>

#include "board/DigIo.h"
#include "board/Logic.h"
#include "board/PanelLink.h"
#include "board/PdPolicy.h"
#include "board/PdSoftRx.h"
#include "board/RailMon.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma2_h417.h"
#include "system/Fault.h"

#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_age.h"

namespace {

/* BMC counters from HCLK (RM 24.2.3): 9-bit field, TX bit rate inside the PD fBitRate window. */
static_assert(CFG_PD_TX_CNT <= CFG_PD_CNT_MAX && CFG_PD_RX_CNT <= CFG_PD_CNT_MAX, "BMC_CLK_CNT over 9 bits");
static_assert(CFG_HCLK_HZ / (2u * (CFG_PD_TX_CNT + 1u)) >= CFG_PD_BIT_MIN_HZ &&
                  CFG_HCLK_HZ / (2u * (CFG_PD_TX_CNT + 1u)) <= CFG_PD_BIT_MAX_HZ,
              "PD TX bit rate outside 270..330 kbps");

/* ---- interrupt <-> task shared state (DTCM) ---- */
__attribute__((aligned(4))) uint8_t s_rx[CFG_PD_BUF_RX];   /* USBPD DMA writes here (RM 24.2.17: 4-byte aligned) */
__attribute__((aligned(4))) uint8_t s_tx[32];              /* our message: header + up to 7 objects */
__attribute__((aligned(4))) uint8_t s_gc[4];               /* GoodCRC: header only */
/* No constructor runs at the start on this core: both must be constant data. __constinit makes anything else a build error. */
__constinit PdLink   s_link;
__constinit PdPolicy s_pd(s_link);
volatile bool     s_gcArmed;           /* GoodCRC to go */
volatile bool     s_phyTx;             /* PHY transmitting */
volatile bool     s_txIsOurs;          /* the transmission in flight is our message, not GoodCRC */
volatile bool     s_txIsHard;          /* it is our Hard Reset */
volatile bool     s_hrIn;              /* Hard Reset received */
volatile bool     s_hrOut;             /* our Hard Reset went out */
volatile uint32_t s_busUs;             /* micros() at the last end of traffic */
volatile uint32_t s_gcCount, s_oddCount, s_oddLast, s_errCount, s_cableResets;

/* ---- task state ---- */
uint8_t  s_cc;              /* 1 or 2 when attached, 0 none */
uint8_t  s_ccCand;          /* line seen high while debouncing */
uint32_t s_ccSinceMs;       /* attach candidate start */
uint32_t s_ccHighMs;        /* CC last seen high */
uint32_t s_pollMs, s_protoMs;
enum Cmp : uint8_t { CMP_REST, CMP_LOW, CMP_HIGH };   /* the rest level, 0.22, 1.23 V */
uint8_t  s_cmpPhase;        /* comparator of the live line */
uint8_t  s_level;           /* rest level in use, index to kRest */
uint32_t s_cmpUs;           /* when it was moved */
uint32_t s_vbusMs;          /* VBUS last seen */
uint8_t  s_rp = PdPolicy::RP_NONE;
uint32_t s_txStartUs;       /* our message handed to the PHY */
uint32_t s_waitUs;          /* since when our message waits for a free line, 0 = it does not */
uint32_t s_busyCount;       /* sent though the line never came free */
uint32_t s_stuckCount;      /* the PHY never reported the end of a send */
uint32_t s_lowCount, s_lowSeen;     /* passes that found the live line low: traffic, decoded or not */
uint32_t s_silentSeen, s_hunts, s_ackSeen;

/* The rest level of the live line is the BMC receiver's threshold. The signal swings 0 to 1.12 V. A sink that draws 3 A sees it up
 * to 0.25 V lower: PD spec table 5-16 wants 0.23 to 0.64 V then, 0.23 to 0.89 V without load. 0.55 V is inside both, 0.66 V
 * (WCH's example) is not. The others are tried only while the line moves and nothing has ever been decoded. */
const uint16_t kRest[] = {CC_CMP_55, CC_CMP_66, CC_CMP_45};
const uint8_t  kRestCv[] = {55u, 66u, 43u};

const char *const kWhy[PdPolicy::W_COUNT] = {
    "", "no 21 or 20 V offer", "under 3 A", "no PD offer from the charger", "charger rejects it", "charger does not answer",
    "send failed", "hard reset", "detached", "PPS under 63 W", "charger says wait", "restarted under a contract",
};

PA_COLD_DATA const char *const kArm[] = {"idle", "asked", "ready", "did it a moment ago", "refuses", "does not answer"};

/* 24 V input present: PSU_OK high from about 15 V (input divider). The output is then not on USB-C. */
bool onBarrel() { return digitalRead(PIN_PSU_OK) != 0; }

/* ================= hot: interrupt side ================= */

inline volatile uint16_t &port(uint8_t cc) { return cc == 2u ? USBPD->PORT_CC2 : USBPD->PORT_CC1; }

inline uint32_t irqOff()
{
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    return gie;
}
inline void irqBack(uint32_t gie) { __asm volatile("csrw 0x800, %0" : : "r"(gie)); }

#if CFG_PD_SOFT_RX
constexpr uint32_t kRing = CFG_PDRX_RING, kPeriod = CFG_HCLK_HZ / CFG_PDRX_HZ;
static_assert(CFG_DMA2_LOGIC2_CH == 8u && CFG_DMA2_TRIG_CH == 4u, "handler names follow the channels");
static_assert(kRing % 16u == 0u && kRing / 2u > CFG_PDRX_GC_SAMPLES, "GoodCRC goes out by the second interrupt at the latest");
__attribute__((aligned(4))) uint16_t s_ring[kRing];   /* DMA2 writes the CC port register here: DTCM */
__constinit PdSoftRx s_soft;
uint32_t           s_at;             /* next sample to look at */
uint32_t           s_softUs;         /* micros() at the last look */
uint32_t           s_after;          /* samples since the message that waits for its GoodCRC */
uint32_t           s_softEdges;
volatile uint32_t  s_overruns, s_softMax;
volatile uint8_t   s_ch;             /* DMA2 channel in use, 0 none */
uint8_t            s_taken;          /* bit n: channel n is with the logic port */

/* No DMA channel is free for good. ch8 serves the logic port only while it listens to I2C, ch4 only while the trigger is in use:
 * we take the one that is not wanted, and change over when that changes. */
uint8_t freeCh() { return (s_taken & 0x80u) == 0u ? 8u : (s_taken & 0x08u) == 0u ? 4u : 0u; }
#endif

constexpr uint16_t kRxIe = CFG_PD_SOFT_RX ? 0u : (IE_RX_ACT | IE_RX_RESET);

void rxMode()
{
    USBPD->CONFIG |= PD_ALL_CLR;   /* RM 24.2.2 */
    USBPD->CONFIG &= (uint16_t)~PD_ALL_CLR;
    USBPD->CONFIG |= kRxIe | IE_TX_END | PD_DMA_EN;
    USBPD->USBPD_DMA   = (uint32_t)s_rx;
    USBPD->CONTROL    &= (uint8_t)~PD_TX_EN;   /* RM 24.2.6: 0 = receive */
    USBPD->BMC_CLK_CNT = CFG_PD_RX_CNT;        /* RM 24.2.3 */
    USBPD->CONTROL    |= BMC_START;
}

void phySend(const uint8_t *buf, uint16_t len, uint8_t sop)
{
    port(s_cc) |= CC_LVE;                      /* RM 24.2.15: low-voltage drive, BMC swing about 1.1 V */
    USBPD->BMC_CLK_CNT = CFG_PD_TX_CNT;
    USBPD->USBPD_DMA   = (uint32_t)buf;
    USBPD->TX_SEL      = sop;                  /* RM 24.2.7 */
    USBPD->BMC_TX_SZ   = len;                  /* RM 24.2.8 */
    USBPD->CONTROL    |= PD_TX_EN;
    USBPD->CONTROL    |= BMC_START;
    s_phyTx = true;
}

/* Moves the comparator of the live line. Never under a send: that would clear CC_LVE. */
void cmpSet(uint8_t phase)
{
    const uint16_t level = phase == CMP_LOW ? CC_CMP_22 : phase == CMP_HIGH ? CC_CMP_123 : kRest[s_level];
    const uint32_t gie   = irqOff();
    if (s_phyTx) {
        port(s_cc) = (uint16_t)(kRest[s_level] | CC_PD | CC_LVE);
        s_cmpPhase = CMP_REST;
    } else {
        port(s_cc) = (uint16_t)(level | CC_PD);
        s_cmpPhase = phase;
    }
    s_cmpUs = micros();
    irqBack(gie);
}

/* A checked frame for us. True: GoodCRC is wanted. */
bool frame(const uint8_t *b, uint16_t n)
{
    if (!s_link.rx(b, n, s_busUs, millis())) {
        return false;
    }
    s_gc[0]   = s_link.gc[0];
    s_gc[1]   = s_link.gc[1];
    s_gcArmed = true;
    return true;
}

void sendGc()
{
    s_gcArmed  = false;
    s_txIsOurs = false;
    phySend(s_gc, 2u, UPD_SOP0);
}

#if CFG_PD_SOFT_RX

/* One behind the DMA: that word may still be on its way */
inline uint32_t ringPos() { return (kRing - 1u - Dma2::ch(s_ch)->CNTR) & (kRing - 1u); }

/* Everything sampled so far. From the DMA interrupt, or from task() with interrupts off. */
void softRx()
{
    const uint32_t us  = micros();
    *(volatile uint32_t *)&pa_irq_in = 22u | 2u << 8;
    const uint32_t to  = ringPos();
    *(volatile uint32_t *)&pa_irq_in = 22u | 3u << 8 | to << 16;
    uint32_t       at  = s_at;
    const bool     old = us - s_softUs > (kRing - 16u) * kPeriod / (CFG_HCLK_HZ / 1000000u);
    s_softUs = us;
    s_at     = to;
    __asm volatile("" : : : "memory");   /* the DMA has written the ring */
    if (s_phyTx) {
        return;   /* our own message: TX_END starts over */
    }
    if (old) {   /* an interrupt held up for a whole ring: samples are overwritten, the message is lost and counted */
        s_overruns = s_overruns + 1u;
        s_soft.restart();
        s_after += kRing;
    } else {
        while (at != to) {
            const uint32_t end = to > at ? to : kRing;
            const uint32_t k   = s_soft.feed(&s_ring[at], end - at);
            at = (at + k) & (kRing - 1u);
            s_after += k;
            if (s_soft.got() == PdSoftRx::NONE) {
                continue;
            }
            s_busUs = us;
            if (s_soft.got() == PdSoftRx::FRAME) {
                if (frame(s_soft.buf(), (uint16_t)(s_soft.len() + 4u))) {
                    s_after = 0u;
                }
            } else if (s_soft.got() == PdSoftRx::HARD) {
                s_hrIn = true;
            } else {
                s_cableResets = s_cableResets + 1u;
            }
        }
        if (s_soft.edges() != s_softEdges) {
            s_softEdges = s_soft.edges();
            s_busUs     = us;
        }
    }
    if (s_gcArmed && s_after >= CFG_PDRX_GC_SAMPLES) {
        sendGc();
    }
}

/* Our message has left: what was sampled of it is not looked at */
void softAfterTx()
{
    s_soft.restart();
    s_at     = ringPos();
    s_softUs = micros();
}

/* RX_STATE and flags of the chip's receiver say nothing at this clock: the decoder knows */
bool rxComing() { return s_soft.active(); }

#else

void onRx(uint8_t aux, uint16_t n)
{
    s_busUs = micros();
    if (aux != PD_RX_SOP0 || n < 6u) {   /* SOP' and SOP'' are for cables: no GoodCRC from a sink. Broken frames land here too */
        s_oddCount = s_oddCount + 1u;
        s_oddLast  = ((uint32_t)aux << 16) | n;
        rxMode();
        return;
    }
    if (!frame(s_rx, n)) {
        rxMode();
        return;
    }
    TIM6->CNT    = 0u;   /* one-shot, its interrupt sends GoodCRC after the inter-frame gap */
    TIM6->CTLR1 |= TIM_CEN;
}

/* RM 24.2.6 RX_STATE: 0 and 1 are waiting for a preamble, above that a frame comes in */
bool rxComing() { return ((USBPD->CONTROL >> 2) & 7u) > 1u; }

#endif

}  // namespace

#if CFG_PD_SOFT_RX
namespace {
/* Half a ring is in */
__attribute__((always_inline)) inline void rxIrq(uint8_t ch)
{
    DMA2->INTFCR = Dma2::all(ch);   /* first: left standing, the interrupt comes again for ever */
    if (s_ch != ch) {
        return;
    }
    uint32_t pc;   /* three updates stood still in here 12-28, 'wdt' tells after the restart */
    __asm volatile("csrr %0, mepc" : "=r"(pc));
    pa_irq_pc = pc;
    pa_irq_n  = pa_irq_n + 1u;
    *(volatile uint32_t *)&pa_irq_in = 22u | 1u << 8;
    const uint32_t t = SysTick0->CNT;
    softRx();
    *(volatile uint32_t *)&pa_irq_in = 22u | 4u << 8;
    const uint32_t d = SysTick0->CNT - t;   /* longest look, 5 ns ticks; a wrap of the 1 ms count is left out */
    if (d < 100000u && d > s_softMax) {
        s_softMax = d;
    }
}
}  // namespace

extern "C" void DMA2_Channel8_IRQHandler(void) PA_IRQ;
extern "C" void DMA2_Channel8_IRQHandler(void) { PaCrumb crumb_(22u); rxIrq(8u); }
extern "C" void DMA2_Channel4_IRQHandler(void) PA_IRQ;
extern "C" void DMA2_Channel4_IRQHandler(void) { PaCrumb crumb_(23u); rxIrq(4u); }
#else
extern "C" void TIM6_IRQHandler(void) PA_IRQ;
extern "C" void TIM6_IRQHandler(void)
{
    TIM6->INTFR = (uint16_t)~TIM_UIF;   /* write 0 to clear */
    if (s_gcArmed) {
        sendGc();
    }
}
#endif

extern "C" void USBPD_IRQHandler(void) PA_IRQ;
extern "C" void USBPD_IRQHandler(void)
{
    const uint8_t st = USBPD->STATUS;   /* RM 24.2.12: flags are write-1-to-clear, BMC_AUX read only */
#if !CFG_PD_SOFT_RX
    if (st & IF_RX_ACT) {
        USBPD->STATUS = IF_RX_ACT;
        onRx((uint8_t)(st & MASK_PD_STAT), USBPD->BMC_BYTE_CNT);
    }
#endif
    if (st & IF_TX_END) {
        USBPD->STATUS = IF_TX_END;
        USBPD->PORT_CC1 &= (uint16_t)~CC_LVE;
        USBPD->PORT_CC2 &= (uint16_t)~CC_LVE;
        s_phyTx = false;
        s_busUs = micros();
        if (s_txIsHard) {
            s_txIsHard = false;
            s_hrOut    = true;
        } else if (s_txIsOurs) {
            s_txIsOurs = false;
            s_link.sentEnd(s_busUs);
        } else {
            s_gcCount = s_gcCount + 1u;
        }
        rxMode();
#if CFG_PD_SOFT_RX
        softAfterTx();
#endif
    }
#if !CFG_PD_SOFT_RX
    if (st & IF_RX_RESET) {
        USBPD->STATUS = IF_RX_RESET;
        if ((st & MASK_PD_STAT) == PD_RX_SOP2_CRST) {
            s_cableResets = s_cableResets + 1u;   /* RM 24.2.12: Cable Reset, not for us */
        } else {
            s_hrIn = true;
        }
        rxMode();
    }
    if (st & BUF_ERR) {
        USBPD->STATUS = BUF_ERR;
        s_errCount    = s_errCount + 1u;
        rxMode();
    }
#endif
}

namespace {

/* ================= task side ================= */

/* Hands our message or Hard Reset to the PHY when the line is free. Interrupts off only for the check and the register writes. */
void pump()
{
    const bool hard = s_pd.wantHard() && !s_hrOut && !s_txIsHard;
    if (s_link.out == PdLink::Queued || hard) {
        const uint32_t us = micros();
        if (s_waitUs == 0u) {
            s_waitUs = us | 1u;
        }
        const bool     late = us - s_waitUs > CFG_PD_BUSY_US;
        const uint32_t gie  = irqOff();
#if CFG_PD_SOFT_RX
        softRx();   /* the line as of now */
        pa_irq_in = 0u;
#endif
        const bool     go   = !s_phyTx && !s_gcArmed && usSince(s_busUs) >= CFG_PD_IFG_US && (late || !rxComing());
        if (go) {
            s_txStartUs = micros();
            if (hard) {
                s_txIsHard = true;
                phySend(s_tx, 0u, UPD_HARD_RESET);   /* RM 24.2.7 TX_SEL: RST1 RST1 RST1 RST2 */
            } else {
                memcpy(s_tx, s_link.buf, s_link.len);
                s_txIsOurs = true;
                s_link.sending();
                phySend(s_tx, s_link.len, UPD_SOP0);
            }
        }
        irqBack(gie);
        if (go) {
            s_busyCount += late ? 1u : 0u;
            s_waitUs = 0u;
        }
        return;
    }
    s_waitUs = 0u;
    if (s_phyTx && (s_txIsOurs || s_txIsHard) && usSince(s_txStartUs) > CFG_PD_TX_MAX_US) {
        const uint32_t gie = irqOff();   /* no TX_END: the PHY back to receive, a failed try */
        if (s_phyTx) {
            s_phyTx = false;
            USBPD->PORT_CC1 &= (uint16_t)~CC_LVE;
            USBPD->PORT_CC2 &= (uint16_t)~CC_LVE;
            if (s_txIsOurs) {
                s_link.sentEnd(micros());
            }
            s_txIsOurs = s_txIsHard = false;
            rxMode();
#if CFG_PD_SOFT_RX
            softAfterTx();
#endif
            s_stuckCount++;
        }
        irqBack(gie);
    }
}

#if CFG_PD_SOFT_RX
PA_COLD void rxStop()
{
    if (s_ch != 0u) {
        NVIC_DisableIRQ(s_ch == 8u ? DMA2_Channel8_IRQn : DMA2_Channel4_IRQn);
        Dma2::stop(s_ch);
        DMA2->INTFCR = Dma2::all(s_ch);
        s_ch = 0u;
    }
}

/* TIM6 paces, the DMA copies the CC port register, an interrupt per half ring decodes */
PA_COLD void rxStart(uint8_t ch)
{
    rxStop();
    const IRQn_Type irq = ch == 8u ? DMA2_Channel8_IRQn : DMA2_Channel4_IRQn;
    Dma2::setup(ch, CFG_DMAREQ_TIM6_UP, &port(s_cc), false, true, 2u, DMA_Priority_Medium);   /* over the display's, under the trip's */
    Dma2::ch(ch)->CFGR |= DMA_CFGR1_HTIE | DMA_CFGR1_TCIE;
    Dma2::go(ch, s_ring, kRing);
    s_ch    = ch;
    s_after = 0u;
    softAfterTx();
    NVIC_SetPriority(irq, 0xA0u);   /* after the ADC's and the DAC slot's, before the network's */
    NVIC_EnableIRQ(irq);
    TIM6->CNT    = 0u;
    TIM6->CTLR1 |= TIM_CEN;
}
#endif

/* Every comparator on, pull-ups off. CC_PD stays set as in WCH's example: this package has no Rd behind it (DS 1.4.23, seen on the
 * bench 26.973), the board has 5.1 k to ground on both lines. */
PA_COLD void phyOff()
{
    NVIC_DisableIRQ(USBPD_IRQn);
    TIM6->CTLR1 &= (uint16_t)~TIM_CEN;
#if CFG_PD_SOFT_RX
    rxStop();
#endif
    s_gcArmed = s_phyTx = s_txIsOurs = s_txIsHard = s_hrIn = s_hrOut = false;
    USBPD->CONFIG   = PD_ALL_CLR;
    USBPD->CONFIG   = 0u;
    USBPD->CONTROL  = 0u;
    USBPD->PORT_CC1 = CC_CMP_22 | CC_PD;
    USBPD->PORT_CC2 = CC_CMP_22 | CC_PD;
    s_cmpPhase      = CMP_REST;
    s_waitUs        = 0u;
}

PA_COLD void phyOn(uint8_t cc)
{
    phyOff();
    s_cc = cc;
    cmpSet(CMP_REST);
    USBPD->CONFIG = (uint16_t)((cc == 2u ? CC_SEL : 0u) | PD_DMA_EN);   /* RM 24.2.2. No input filter, as in WCH's example */
    rxMode();
#if CFG_PD_SOFT_RX
    rxStart(freeCh());
#endif
    NVIC_EnableIRQ(USBPD_IRQn);
}

PA_COLD void unplugged(uint32_t now)
{
    phyOff();
    s_cc     = 0u;
    s_ccCand = 0u;
    s_rp     = PdPolicy::RP_NONE;
    s_pd.detach(now);
}

PA_COLD void plugged(uint8_t cc, uint32_t now)
{
    s_level    = 0u;
    s_lowCount = s_lowSeen = s_hunts = 0u;
    s_silentSeen = s_pd.n.silent + s_pd.n.getCap;
    s_ackSeen  = s_link.nAck;
    s_ccHighMs = s_vbusMs = now;
    s_rp       = PdPolicy::RP_NONE;
    s_pd.attach(now);
    phyOn(cc);
}

/* A listening time passed without a word. Both lines pulled up (A-to-C cables): the other one next. The line moves but nothing
 * is decoded: another threshold. Counted and shown by `pd`. */
PA_COLD void hunt()
{
    const uint32_t silent = s_pd.n.silent + s_pd.n.getCap;
    if (silent == s_silentSeen || s_pd.spoken() || s_link.nAck != s_ackSeen || s_phyTx || s_gcArmed || s_link.busy()) {
        return;
    }
    s_silentSeen       = silent;
    const bool moved   = s_lowCount != s_lowSeen;
    s_lowSeen          = s_lowCount;
    const uint8_t other = s_cc == 2u ? 1u : 2u;
    if (port(other) & PA_CC_AI) {
        s_hunts++;
        phyOn(other);
    } else if (moved) {
        s_hunts++;
        s_level = (uint8_t)((s_level + 1u) % (sizeof(kRest) / sizeof(kRest[0])));
        cmpSet(CMP_REST);
    }
}

bool canReceive()
{
#if CFG_PD_SOFT_RX
    return freeCh() != 0u;
#else
    return true;
#endif
}

/* No plug yet: both comparators at 0.22 V. A message pulls the line low for microseconds, so a line counts as gone only after
 * CFG_PD_CC_LOW_MS (26.971: one low look used to start the wait again, the plug took 0.6 s). */
PA_COLD void ccWait(uint32_t now)
{
    const bool    c1 = (USBPD->PORT_CC1 & PA_CC_AI) != 0u;
    const bool    c2 = (USBPD->PORT_CC2 & PA_CC_AI) != 0u;
    const bool    vb = digitalRead(PIN_PD_OK) != 0 && canReceive();
    const uint8_t l  = c1 ? 1u : c2 ? 2u : 0u;
    if (!vb) {
        s_ccCand = 0u;   /* attached means VBUS too: after a Hard Reset CC stays up without it */
        return;
    }
    if (l != 0u && (s_ccCand == 0u || l == s_ccCand)) {
        s_ccHighMs = now;
        if (s_ccCand == 0u) {
            s_ccCand    = l;
            s_ccSinceMs = now;
        }
    }
    if (s_ccCand == 0u) {
        return;
    }
    if ((uint32_t)(now - s_ccHighMs) >= CFG_PD_CC_LOW_MS) {
        s_ccCand = 0u;
    } else if ((uint32_t)(now - s_ccSinceMs) >= (onBarrel() ? CFG_PD_ATTACH_MS : CFG_PD_ATTACH_USB_MS) && l == s_ccCand) {
        plugged(l, now);
    }
}

/* Attached: is it still in, and which current does Rp tell. On the live line 0.22 V is attach, 1.23 V splits
 * 1.5 A and 3.0 A (5.1 k: 0.41 / 0.92 / 1.68 V). Another level is looked at only for a moment on a quiet line: probe(). */
PA_COLD_SEC void ccPoll(uint32_t now)   /* every CFG_PD_CC_POLL_MS while a plug is in */
{
    if (s_cmpPhase != CMP_REST) {
        return;   /* probe() takes it back */
    }
    const bool quiet = !s_phyTx && !s_gcArmed && !rxComing() && usSince(s_busUs) >= CFG_PD_CC_QUIET_MS * 1000u;
    const bool hi    = (port(s_cc) & PA_CC_AI) != 0u;
    if (hi || !quiet) {
        s_ccHighMs = now;
    }
    if (digitalRead(PIN_PD_OK) || s_pd.vbusMayDrop()) {   /* a Hard Reset takes VBUS away for up to 2 s: still plugged in */
        s_vbusMs = now;
    }
    if ((uint32_t)(now - s_ccHighMs) >= CFG_PD_DETACH_MS || (uint32_t)(now - s_vbusMs) >= CFG_PD_DETACH_MS) {
        unplugged(now);
        Debug::printf("\r\n  PD: detached\r\n");
        return;
    }
    if (!quiet) {
        return;
    }
    if (!hi && (uint32_t)(now - s_ccHighMs) >= CFG_PD_DETACH_MS / 3u) {
        cmpSet(CMP_LOW);    /* a default Rp gives 0.41 V: there, but under the rest level */
    } else if (hi && s_pd.wantRp()) {
        cmpSet(CMP_HIGH);   /* 1.5 A or 3.0 A */
    }
}

PA_COLD_SEC void probed(uint8_t was, bool hi)
{
    if (was == CMP_LOW && hi) {
        s_ccHighMs = millis();
        s_rp       = PdPolicy::RP_DEF;
        s_pd.rpRead();
    } else if (was == CMP_HIGH) {
        s_rp = hi ? PdPolicy::RP_3A0 : PdPolicy::RP_1A5;
        s_pd.rpRead();
    }
}

/* The level looked at for a moment: read, and the comparator back to rest. Traffic in between: the read counts for nothing. */
void probe()
{
    if (s_cc == 0u || s_cmpPhase == CMP_REST || usSince(s_cmpUs) < CFG_PD_CMP_US) {
        return;
    }
    const uint8_t was  = s_cmpPhase;
    const bool    hi   = (port(s_cc) & PA_CC_AI) != 0u;
    const bool    busy = s_phyTx || s_gcArmed || rxComing();
    cmpSet(CMP_REST);
    if (!busy) {
        probed(was, hi);
    }
}

PA_COLD void lostSay(const char *why)   /* the output is off already */
{
    Fault::raise(FAULT_PD_LOST, s_pd.why(), faultRuntimeSeverity(FAULT_PD_LOST));
    Debug::printf("\r\n  PD: output off, %s (%s)\r\n", why, kWhy[s_pd.why()]);
}

PA_COLD void i2cOff()   /* 24 V gone with both channels lent: USB-C comes first */
{
    Logic::listen(LogicTap::Bus::Off);
    Debug::printf("\r\n  I2C listening off, USB-C needs the channel\r\n");
}

/* What the policy has to tell */
PA_COLD void tell(uint8_t ev)
{
    if (ev & PdPolicy::EV_HARD_IN) {
        Debug::printf("\r\n  PD: hard reset\r\n");
    }
    if (ev & PdPolicy::EV_HARD_OUT) {
        Debug::printf("\r\n  PD: hard reset sent\r\n");
    }
    if (ev & PdPolicy::EV_REFUSED) {
        Fault::raise(FAULT_PD_REFUSED, s_pd.why(), faultRuntimeSeverity(FAULT_PD_REFUSED));
        Debug::printf("\r\n  PD: refused, %s\r\n", kWhy[s_pd.why()]);
    }
    if (ev & PdPolicy::EV_NO_ARM) {
        Debug::printf("\r\n  PD: charger not reset, panel %s\r\n", kArm[(uint8_t)PanelLink::resume()]);
    }
    if (ev & PdPolicy::EV_CONTRACT) {
        Debug::printf("\r\n  PD: %u V 3 A\r\n", (unsigned)(s_pd.mv() / 1000u));
    }
}

uint8_t panelArm()
{
    const PanelLink::Resume r = PanelLink::resume();
    return r == PanelLink::Resume::Armed ? 1u : r == PanelLink::Resume::Idle || r == PanelLink::Resume::Asked ? 0u : 2u;
}

/* A USB-C source is on: its protocol, ms apart. Without one (the 24 V jack) nothing of it runs. */
PA_COLD void attached(uint32_t now)
{
    if (s_hrIn) {
        s_hrIn = false;
        if (!onBarrel()) {
            PanelLink::resumeArm(true);   /* VBUS goes in 25 ms: the panel is to bring us back */
        }
        s_pd.hardIn(now);
        s_rp = PdPolicy::RP_NONE;
    }
    if (s_hrOut) {
        s_hrOut = false;
        s_pd.hardSent(now);
    }
    uint32_t rail = 0u;
    const PdPolicy::Env e = {onBarrel(), panelArm(), s_rp, !onBarrel() && RailMon::vinMv(rail, CFG_RAILS_MAX_AGE_MS) && rail >= CFG_SUPPLY_LOW_MV};
    s_pd.step(now, micros(), e);
    if (s_pd.takeArm()) {
        PanelLink::resumeArm(false);
    }
    if (s_pd.takeForget()) {
        PanelLink::resumeForget();
    }
    hunt();
    if (const uint8_t ev = s_pd.events()) {
        tell(ev);
    }
}

/* ================= console ================= */

PA_COLD_DATA const char *const kSt[] = {"no plug", "listening", "requested", "waiting", "changing", "ready", "soft reset", "hard reset"};

PA_COLD const char *msgName(uint16_t h)
{
    static PA_COLD_DATA const char *const kCtrl[] = {"0", "GoodCRC", "GotoMin", "Accept", "Reject", "Ping", "PS_RDY", "Get_Source_Cap",
                                        "Get_Sink_Cap", "DR_Swap", "PR_Swap", "VCONN_Swap", "Wait", "Soft_Reset", "Data_Reset",
                                        "Data_Reset_Complete", "Not_Supported", "Get_Source_Cap_Ext", "Get_Status", "FR_Swap",
                                        "Get_PPS_Status", "Get_Country_Codes", "Get_Sink_Cap_Ext"};
    const uint8_t t = pd::hType(h);
    if (pd::hExt(h)) {
        return t == pd::X_SRC_CAP_EXT ? "Source_Cap_Ext" : "extended";
    }
    if (pd::hNdo(h) == 0u) {
        return t < sizeof(kCtrl) / sizeof(kCtrl[0]) ? kCtrl[t] : "control";
    }
    switch (t) {
    case pd::D_SRC_CAP: return "Source_Capabilities";
    case pd::D_REQUEST: return "Request";
    case pd::D_BIST: return "BIST";
    case pd::D_SNK_CAP: return "Sink_Capabilities";
    case 6u: return "Alert";
    case pd::D_VDM: return "VDM";
    default: return "data";
    }
}

PA_COLD void printLog()
{
    static PA_COLD_DATA const char *const kKind[] = {"<", ">", "> no GoodCRC", "plug in", "plug out", "< Hard Reset", "> Hard Reset", ""};
    const uint16_t total = s_pd.records();
    for (uint16_t i = 0; i < total; i++) {
        const PdPolicy::Rec &r = s_pd.record(i);
        if (r.kind > PdPolicy::T_TX_FAIL) {
            Debug::printf("  %8lu ms  %s\r\n", (unsigned long)r.ms, kKind[r.kind]);
            continue;
        }
        Debug::printf("  %8lu ms  %s %s  PD%u id %u  %04x", (unsigned long)r.ms, kKind[r.kind], msgName(r.hdr),
                      pd::hRev(r.hdr) + 1u, (unsigned)pd::hId(r.hdr), (unsigned)r.hdr);
        if (pd::hNdo(r.hdr) != 0u) {
            Debug::printf(" %08lx", (unsigned long)r.obj);
        }
        if (r.kind != PdPolicy::T_RX && r.tries != 0u) {
            Debug::printf("%s", (r.tries & 0x80u) != 0u ? "  answered without GoodCRC" : "");
            if ((r.tries & 0x7Fu) != 0u) {
                Debug::printf("  retries %u", (unsigned)((r.tries & 3u) + (r.tries >> 2) * (CFG_PD_RETRIES + 1u)));
            }
        }
        Debug::printf("\r\n");
    }
}

PA_COLD void cmdPd(uint8_t argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "log") == 0) {
        printLog();
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "reset") == 0) {
        Debug::printf(s_cc != 0u ? "  the charger cuts its power for 1 s\r\n" : "  no plug\r\n");
        s_pd.askHard(millis());
        return;
    }
    static PA_COLD_DATA const char *const kRp[] = {"-", "default", "1.5 A", "3.0 A"};
    char a[12], b[12], c[12];
    const PdPolicy::Counts &n = s_pd.n;
    Debug::printf("  PD %s, CC%u, Rp %s, PD%u, 24 V in %s, VBUS %s\r\n", kSt[(uint8_t)s_pd.state()], (unsigned)s_cc,
                  kRp[s_rp], s_link.rev >= pd::kRev3 ? 3u : 2u, onBarrel() ? "yes" : "no", digitalRead(PIN_PD_OK) ? "yes" : "no");
    for (uint8_t i = 0; i < s_pd.offers(); i++) {
        const uint32_t p = s_pd.offer(i);
        if ((p >> 30) == 0u) {
            Debug::printf("  %u fixed %s V %s A\r\n", (unsigned)(i + 1u),
                          Debug::fixed(a, sizeof(a), (int32_t)(((p >> 10) & 0x3FFu) * 5u), 2),
                          Debug::fixed(b, sizeof(b), (int32_t)(p & 0x3FFu), 2));
        } else if ((p >> 28) == 0xCu) {
            Debug::printf("  %u PPS %s-%s V %s A%s\r\n", (unsigned)(i + 1u),
                          Debug::fixed(a, sizeof(a), (int32_t)(((p >> 8) & 0xFFu) * 10u), 2),
                          Debug::fixed(b, sizeof(b), (int32_t)(((p >> 17) & 0xFFu) * 10u), 2),
                          Debug::fixed(c, sizeof(c), (int32_t)((p & 0x7Fu) * 5u), 2),
                          (p & (1u << 27)) != 0u ? ", power limited" : "");
        } else {
            Debug::printf("  %u other %08lx\r\n", (unsigned)(i + 1u), (unsigned long)p);
        }
    }
    if (s_pd.pick() != 0u) {
        Debug::printf("  pick %u%s\r\n", (unsigned)s_pd.pick(), s_pd.pickPps() ? " PPS" : "");
    }
    Debug::printf("  contract %s V %s A%s, output %s\r\n", Debug::fixed(a, sizeof(a), (int32_t)(s_pd.mv() / 10u), 2),
                  Debug::fixed(b, sizeof(b), (int32_t)(s_pd.ma() / 10u), 2), s_pd.ok() ? " OK" : "",
                  UsbPd::sourceGate() ? "blocked" : "allowed");
    if (!s_pd.ok() && s_pd.why() != PdPolicy::W_NONE) {
        Debug::printf("  why: %s\r\n", kWhy[s_pd.why()]);
    }
    if (s_cc != 0u && !s_pd.spoken()) {
        Debug::printf("  %s\r\n", s_lowCount != 0u ? "line moves, nothing decoded" : "charger silent: unplug, plug in, switch on");
    }
    Debug::printf("  offers %lu req %lu acc %lu rej %lu wait %lu rdy %lu refused %lu\r\n", (unsigned long)n.caps,
                  (unsigned long)n.requests, (unsigned long)n.accepts, (unsigned long)n.rejects, (unsigned long)n.waits,
                  (unsigned long)n.ready, (unsigned long)n.refused);
    Debug::printf("  refresh %lu failed %lu, no answer %lu, unexpected %lu, busy Rp %lu, silent %lu, asked %lu\r\n",
                  (unsigned long)n.refresh, (unsigned long)n.refreshFail, (unsigned long)n.timeouts, (unsigned long)n.odd,
                  (unsigned long)n.txNg, (unsigned long)n.silent, (unsigned long)n.getCap);
    Debug::printf("  soft reset in %lu out %lu, hard in %lu out %lu, cable %lu, restarted under a contract %lu, panel %s, no %lu\r\n", (unsigned long)n.softIn, (unsigned long)n.softOut,
                  (unsigned long)n.hardIn, (unsigned long)n.hardOut, (unsigned long)s_cableResets, (unsigned long)n.restarts,
                  kArm[(uint8_t)PanelLink::resume()], (unsigned long)n.armNo);
    Debug::printf("  rx %lu dup %lu full %lu short %lu held %lu other %lu (%05lx) err %lu\r\n", (unsigned long)s_link.nRx,
                  (unsigned long)s_link.nDup, (unsigned long)s_link.nFull, (unsigned long)s_link.nShort, (unsigned long)s_link.nHeld,
                  (unsigned long)s_oddCount, (unsigned long)s_oddLast, (unsigned long)s_errCount);
    Debug::printf("  tx %lu retries %lu lost %lu no GoodCRC but answered %lu, GoodCRC %lu, line busy %lu, stuck %lu\r\n",
                  (unsigned long)s_link.nTx, (unsigned long)s_link.nRetry, (unsigned long)s_link.nTxFail,
                  (unsigned long)s_link.nImplicit, (unsigned long)s_gcCount, (unsigned long)s_busyCount, (unsigned long)s_stuckCount);
#if CFG_PD_SOFT_RX
    Debug::printf("  soft rx %lu crc %lu code %lu cut %lu long %lu cable %lu glitch %lu, overrun %lu, longest %lu ns, DMA2 ch%u\r\n",
                  (unsigned long)s_soft.nFrame, (unsigned long)s_soft.nCrc, (unsigned long)s_soft.nCode, (unsigned long)s_soft.nCut,
                  (unsigned long)s_soft.nLong, (unsigned long)s_soft.nCableMsg, (unsigned long)s_soft.nGlitch, (unsigned long)s_overruns,
                  (unsigned long)(s_softMax * 5u), (unsigned)s_ch);
#endif
    Debug::printf("  threshold 0.%02u V, line low %lu, hunts %lu, STATUS %02x CONTROL %02x\r\n", (unsigned)kRestCv[s_level],
                  (unsigned long)s_lowCount, (unsigned long)s_hunts, (unsigned)USBPD->STATUS, (unsigned)USBPD->CONTROL);
}

}  // namespace

bool UsbPd::contractOk() { return s_pd.ok(); }

/* PSU_OK low is no lost supply then: the jack is empty, VBUS carries the board, and the input rail is watched by itself */
bool UsbPd::regaining()
{
    return !s_pd.ok() && !onBarrel() && digitalRead(PIN_PD_OK) != 0 && (s_cc == 0u || s_pd.standing());
}

PA_COLD bool UsbPd::contract(uint16_t &mv, uint16_t &ma)
{
    mv = s_pd.mv();
    ma = s_pd.ma();
    return s_pd.ok();
}

const char *UsbPd::sourceGate()
{
    if (s_pd.ok() || onBarrel()) {
        return nullptr;
    }
    if (s_cc == 0u && !digitalRead(PIN_PD_OK)) {
        return nullptr;   /* no USB-C at all: the board runs on the input below the PSU_OK threshold */
    }
    return "USB-C: no 21 or 20 V at 3 A";
}

PA_COLD void UsbPd::begin()
{
    RCC_HBPeriphClockCmd(RCC_HBPeriph_USBPD, ENABLE);     /* RM RCC_HBPCENR bit 19 */
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM6, ENABLE);
    pinAlternate(PIN_USB_CC1, CFG_PD_CC_AF, GPIO_Mode_AF_PP, GPIO_Speed_Medium);   /* RM Table 9-10, AFIO clock on */
    pinAlternate(PIN_USB_CC2, CFG_PD_CC_AF, GPIO_Mode_AF_PP, GPIO_Speed_Medium);
    AFIO->PCFR1 |= AFIO_PCFR1_USBPD_CC_HVT;                /* RM 9.3.2.1: high-threshold CC input */

#if CFG_PD_SOFT_RX
    static_assert(kPeriod >= 20u && kPeriod <= 65536u && CFG_HCLK_HZ / kPeriod - CFG_PDRX_HZ < 1000u, "TIM6 sets the sample rate");
    TIM6->CTLR1     = TIM_URS;
    TIM6->PSC       = 0u;
    TIM6->ATRLR     = (uint16_t)(kPeriod - 1u);
    TIM6->SWEVGR    = TIM_UG;
    TIM6->INTFR     = (uint16_t)~TIM_UIF;
    TIM6->DMAINTENR = TIM_UDE;   /* each update asks the DMA for a sample, no interrupt */
#else
    /* TIM6 one-shot: CFG_PD_IFG_US from start to update, then it stops (OPM). URS: only overflow interrupts. */
    static_assert(CFG_HCLK_HZ % CFG_PD_TIM_HZ == 0u && CFG_HCLK_HZ / CFG_PD_TIM_HZ <= 65536u, "TIM6 prescaler");
    TIM6->CTLR1     = TIM_URS | TIM_OPM;
    TIM6->PSC       = (uint16_t)(CFG_HCLK_HZ / CFG_PD_TIM_HZ - 1u);
    TIM6->ATRLR     = (uint16_t)(CFG_PD_IFG_US * (CFG_PD_TIM_HZ / 1000000u) - 1u);
    TIM6->SWEVGR    = TIM_UG;   /* loads PSC; URS keeps it from interrupting */
    TIM6->INTFR     = (uint16_t)~TIM_UIF;
    TIM6->DMAINTENR = TIM_UIE;
    NVIC_EnableIRQ(TIM6_IRQn);
#endif

    USBPD->STATUS = BUF_ERR | IF_RX_BIT | IF_RX_BYTE | IF_RX_ACT | IF_RX_RESET | IF_TX_END;
    s_pollMs = millis();
    unplugged(s_pollMs);
}

/* The logic port wants DMA2 ch8 (I2C listening) or ch4 (trigger), or gives it back. We go to the other one: a message under way is
 * lost, and it comes again. Both wanted: with 24 V in USB-C is not needed, on USB power the second one has to wait: false. */
PA_COLD bool UsbPd::lendDma(uint8_t ch, bool on)
{
#if CFG_PD_SOFT_RX
    const uint8_t was = s_taken, bit = (uint8_t)(1u << (ch - 1u));
    s_taken = on ? (uint8_t)(was | bit) : (uint8_t)(was & ~bit);
    if (!on) {
        return true;
    }
    if (freeCh() == 0u && !onBarrel()) {
        s_taken = was;
        return false;
    }
    if (s_ch == ch) {
        if (freeCh() != 0u) {
            rxStart(freeCh());
        } else {
            unplugged(millis());
        }
    }
#else
    (void)ch;
    (void)on;
#endif
    return true;
}

void UsbPd::task()
{
    const uint32_t now = millis();
    if (DigIo::g_active && !canReceive() && !onBarrel()) {
        DigIo::giveCh8();
    }
    if (!canReceive() && !onBarrel() && Logic::listening() == LogicTap::Bus::I2c) {
        i2cOff();
    }
    if ((uint32_t)(now - s_pollMs) >= CFG_PD_CC_POLL_MS) {
        s_pollMs = now;
        if (s_cc == 0u) {
            ccWait(now);
        } else {
            ccPoll(now);
        }
    }
    if (s_cc != 0u) {
        probe();
        if (s_cmpPhase == CMP_REST && !s_phyTx && s_rp != PdPolicy::RP_DEF && (port(s_cc) & PA_CC_AI) == 0u) {
            s_lowCount++;
        }
        /* its times are whole ms: not every pass, it runs from flash. A GoodCRC that came or is late: at once */
        const bool gc = s_link.gotGc || (s_link.awaitGc && usSince(s_link.endUs) > CFG_PD_GC_WAIT_US);
        if (now != s_protoMs || s_hrIn || s_hrOut || s_link.tail != s_link.head || gc) {
            s_protoMs = now;
            attached(now);
        }
        pump();
    }

    /* The contract went while the output runs on USB-C: everything off. */
    if (SourceEnable::cosOn()) {
        if (const char *why = sourceGate()) {
            SourceEnable::safe();
            lostSay(why);
        }
    }
}

PA_COLD_DATA const Console::Cmd UsbPd::cmds[] = {
    {"pd", "pd [log|reset]: USB-C state, last messages, charger starts over", cmdPd},
};
const uint8_t UsbPd::kCmdCount = (uint8_t)(sizeof(UsbPd::cmds) / sizeof(UsbPd::cmds[0]));
