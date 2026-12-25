/*
 * board/UsbPd.cpp - USB-C PD sink, 21 V 3 A only. See UsbPd.h. Register sources: RM V1.7 chapter 24 (USBPD),
 * 9.3.2.1 (AFIO_PCFR1 USBPD_CC_HVT), Table 9-10 (CC pins push-pull alternate), DS Table 2-2-17 (PB3/PB4 AF4).
 * Base address and bit names from WCH's ch32h417.h / ch32h417_usbpd.h (USBPD at 0x40024400: the RM memory map
 * row, not the 0x40027000 in RM Table 24-1).
 *
 * Interrupt side (ITCM, hot): RX_ACT copies the message to a small queue and arms TIM6; TIM6 sends GoodCRC after
 * CFG_PD_IFG_US. TX_END turns the PHY back to receive. RX_RESET (Hard Reset from the source) sets a flag.
 * task() side: CC attach and detach, the policy, our own messages with GoodCRC wait and retries.
 *
 * PA_COLD (include/pa_cold.h) marks code that is not hot (policy, parsing, console, init): it runs from flash
 * through the V5F I-cache (MEMORY_MAP rule 2). The interrupt side, pump(), timers() and task() stay in ITCM.
 */
#include "pa_irq.h"
#include "board/UsbPd.h"

#include <string.h>

#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_age.h"


namespace {

/* ---- PD message fields (USB PD R3.1 6.2.1) ---- */
enum : uint8_t {
    C_GOODCRC = 0x01, C_GOTOMIN = 0x02, C_ACCEPT = 0x03, C_REJECT = 0x04, C_PING = 0x05, C_PS_RDY = 0x06,
    C_GET_SNK_CAP = 0x08, C_WAIT = 0x0C, C_SOFT_RESET = 0x0D, C_NOT_SUPPORTED = 0x10,
    D_SRC_CAP = 0x01, D_REQUEST = 0x02, D_SNK_CAP = 0x04,
};
constexpr uint8_t kRevPd2 = 1u, kRevPd3 = 2u;

/* BMC counters from HCLK (RM 24.2.3): 9-bit field, TX bit rate inside the PD fBitRate window. */
static_assert(CFG_PD_TX_CNT <= CFG_PD_CNT_MAX && CFG_PD_RX_CNT <= CFG_PD_CNT_MAX, "BMC_CLK_CNT over 9 bits");
static_assert(CFG_HCLK_HZ / (2u * (CFG_PD_TX_CNT + 1u)) >= CFG_PD_BIT_MIN_HZ &&
                  CFG_HCLK_HZ / (2u * (CFG_PD_TX_CNT + 1u)) <= CFG_PD_BIT_MAX_HZ,
              "PD TX bit rate outside 270..330 kbps");

/* ---- interrupt <-> task shared state (DTCM) ---- */
struct Msg {
    uint16_t hdr;
    uint8_t  len;           /* data bytes after the header */
    uint8_t  pad;
    uint32_t obj[7];
};
__attribute__((aligned(4))) uint8_t s_rx[CFG_PD_BUF_RX];   /* USBPD DMA writes here (RM 24.2.17: 4-byte aligned) */
__attribute__((aligned(4))) uint8_t s_tx[32];              /* our message: header + up to 7 objects */
__attribute__((aligned(4))) uint8_t s_gc[4];               /* GoodCRC: header only */
Msg               s_q[CFG_PD_RXQ];
volatile uint8_t  s_qHead, s_qTail;
volatile uint8_t  s_rev = kRevPd2;     /* header spec revision we send */
volatile int8_t   s_lastRxId = -1;     /* duplicate filter; -1 after a reset */
volatile bool     s_gcArmed;           /* TIM6 running, GoodCRC to go */
volatile bool     s_phyTx;             /* PHY transmitting */
volatile bool     s_txIsOurs;          /* the transmission in flight is our message, not GoodCRC */
volatile bool     s_awaitGc;           /* our message sent, GoodCRC not in yet */
volatile bool     s_gotGc;
volatile uint8_t  s_txId;              /* MessageID of our next / current message */
volatile bool     s_hrIn;              /* Hard Reset received */
volatile bool     s_hrOut;             /* our Hard Reset went out */
volatile uint32_t s_busUs;             /* micros() at the last end of traffic */
volatile uint32_t s_txEndUs;
volatile uint32_t s_rxCount, s_txCount, s_dropCount, s_errCount, s_dupCount;

/* ---- task state ---- */
enum class St : uint8_t { Detached, Attaching, WaitCaps, WaitAccept, WaitPsRdy, Ready, SoftReset, Failed };
enum class Out : uint8_t { Idle, Queued, Sent, Done, Failed };
enum Why : uint8_t {
    W_NONE, W_NO_21V, W_LOW_I, W_NO_PD, W_REJECT, W_TIMEOUT, W_TX_FAIL, W_HARD_RESET, W_DETACH, W_COUNT
};
const char *const kWhy[W_COUNT] = {
    "", "no 21 V offer", "21 V under 3 A", "no PD source", "request rejected", "no answer", "send failed",
    "hard reset", "detached",
};
enum Rp : uint8_t { RP_NONE, RP_DEF, RP_1A5, RP_3A0 };

St       s_st = St::Detached;
Out      s_out = Out::Idle;
uint8_t  s_outTries;
uint8_t  s_outLen;
uint8_t  s_cc;              /* 1 or 2 when attached, 0 none */
uint8_t  s_ccCand;          /* line seen high while debouncing */
uint32_t s_ccSinceMs;       /* attach candidate start, or the last time CC was seen high while attached */
uint32_t s_pollMs;
uint8_t  s_cmpPhase;        /* active line comparator: 0 = 0.22 V, 1 = 0.66 V, 2 = 1.23 V */
uint8_t  s_rp = RP_NONE;
bool     s_hi66, s_hi123;
uint32_t s_stateMs;         /* millis() when the state timer started */
uint32_t s_timeoutMs;
uint8_t  s_resets;          /* soft or hard resets sent since attach */
bool     s_afterWait;       /* WaitAccept timer is the Wait back-off: request again when it runs out */
uint32_t s_txStartUs;       /* our message handed to the PHY */
uint32_t s_pdo[7];
uint8_t  s_npdo;
uint8_t  s_pick;            /* object position requested for 21 V, 0 = refused */
bool     s_pickPps;
uint8_t  s_why = W_NO_PD;
bool     s_ok;              /* 21 V 3 A contract in place */
uint16_t s_mv, s_ma;        /* contract in place (5 V when refused) */
uint16_t s_reqMv, s_reqMa;  /* what the request in flight asks for */
uint32_t s_ppsMs;           /* last PPS request */
uint32_t s_ppsDeferMs;
bool     s_ppsRefresh;      /* the request in flight is a PPS refresh: the contract stands meanwhile */

/* ================= hot: interrupt side ================= */

inline volatile uint16_t &port(uint8_t cc) { return cc == 2u ? USBPD->PORT_CC2 : USBPD->PORT_CC1; }

void rxMode()
{
    USBPD->CONFIG |= PD_ALL_CLR;   /* RM 24.2.2 */
    USBPD->CONFIG &= (uint16_t)~PD_ALL_CLR;
    USBPD->CONFIG |= IE_RX_ACT | IE_RX_RESET | IE_TX_END | PD_DMA_EN;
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

inline uint16_t header(uint8_t type, uint8_t ndo, uint8_t id)
{
    /* Ext 0, NumDO, MessageID, PowerRole 0 = sink, SpecRev, DataRole 0 = UFP, type */
    return (uint16_t)(((uint16_t)ndo << 12) | ((uint16_t)(id & 7u) << 9) | ((uint16_t)s_rev << 6) | type);
}

void onRx(uint8_t aux, uint16_t n)
{
    s_busUs = micros();
    if (aux != PD_RX_SOP0 || n < 6u) {   /* SOP' / SOP'' are for cables: no GoodCRC from a sink */
        rxMode();
        return;
    }
    const uint16_t h    = (uint16_t)(s_rx[0] | (s_rx[1] << 8));
    const uint8_t  type = (uint8_t)(h & 0x1Fu);
    const uint8_t  ndo  = (uint8_t)((h >> 12) & 7u);
    const uint8_t  id   = (uint8_t)((h >> 9) & 7u);
    const bool     ext  = (h & 0x8000u) != 0u;
    if (!ext && ndo == 0u && type == C_GOODCRC) {
        if (s_awaitGc && id == s_txId) {
            s_awaitGc = false;
            s_gotGc   = true;
        }
        rxMode();
        return;
    }
    if ((uint16_t)(n - 6u) < (uint16_t)(ndo * 4u)) {
        s_errCount++;   /* shorter than its header says: no GoodCRC */
        rxMode();
        return;
    }
    s_rxCount++;
    /* GoodCRC after the inter-frame gap: TIM6 one-shot, its interrupt sends it */
    const uint16_t g = header(C_GOODCRC, 0u, id);
    s_gc[0]          = (uint8_t)g;
    s_gc[1]          = (uint8_t)(g >> 8);
    s_gcArmed        = true;
    TIM6->CNT        = 0u;
    TIM6->CTLR1     |= TIM_CEN;

    const bool softReset = !ext && ndo == 0u && type == C_SOFT_RESET;
    if (!softReset && (int8_t)id == s_lastRxId) {
        s_dupCount++;   /* a retry of a message we already took */
        return;
    }
    s_lastRxId = (int8_t)id;
    const uint8_t head = s_qHead;
    if ((uint8_t)(head - s_qTail) >= CFG_PD_RXQ) {
        s_dropCount++;
        return;
    }
    Msg     &m   = s_q[head & (CFG_PD_RXQ - 1u)];
    uint16_t len = (uint16_t)(n - 6u);   /* byte count holds header 2 + data + CRC 4 [I] */
    if (len > sizeof(m.obj)) {
        len = sizeof(m.obj);
    }
    m.hdr = h;
    m.len = (uint8_t)len;
    memcpy(m.obj, &s_rx[2], len);
    s_qHead = (uint8_t)(head + 1u);
}

}  // namespace

extern "C" void TIM6_IRQHandler(void) PA_IRQ;
extern "C" void TIM6_IRQHandler(void)
{
    TIM6->INTFR = (uint16_t)~TIM_UIF;   /* write 0 to clear */
    if (s_gcArmed) {
        s_gcArmed  = false;
        s_txIsOurs = false;
        phySend(s_gc, 2u, UPD_SOP0);
    }
}

extern "C" void USBPD_IRQHandler(void) PA_IRQ;
extern "C" void USBPD_IRQHandler(void)
{
    const uint8_t st = USBPD->STATUS;   /* RM 24.2.12: flags are write-1-to-clear, BMC_AUX read only */
    if (st & IF_RX_ACT) {
        USBPD->STATUS = IF_RX_ACT;
        onRx((uint8_t)(st & MASK_PD_STAT), USBPD->BMC_BYTE_CNT);
    }
    if (st & IF_TX_END) {
        USBPD->STATUS = IF_TX_END;
        USBPD->PORT_CC1 &= (uint16_t)~CC_LVE;
        USBPD->PORT_CC2 &= (uint16_t)~CC_LVE;
        s_phyTx   = false;
        s_busUs   = micros();
        if (s_txIsOurs) {
            s_txIsOurs = false;
            s_txEndUs  = s_busUs;
            s_awaitGc  = true;
        }
        s_txCount++;
        rxMode();
    }
    if (st & IF_RX_RESET) {
        USBPD->STATUS = IF_RX_RESET;
        s_hrIn = true;
        rxMode();
    }
    if (st & BUF_ERR) {
        USBPD->STATUS = BUF_ERR;
        s_errCount++;
        rxMode();
    }
}

namespace {

/* ================= task side ================= */

/* Starts the queued message if the bus is free. Interrupts off only for the check and the register writes. */
void pump()
{
    if (s_out == Out::Queued) {
        uint32_t gie;
        __asm volatile("csrr %0, 0x800" : "=r"(gie));
        __disable_irq();
        const bool free = !s_phyTx && !s_gcArmed && !s_awaitGc && usSince(s_busUs) >= CFG_PD_IFG_US;
        if (free) {
            s_gotGc     = false;
            s_txIsOurs  = true;
            s_txStartUs = micros();
            phySend(s_tx, s_outLen, UPD_SOP0);
            s_out = Out::Sent;
        }
        __asm volatile("csrw 0x800, %0" : : "r"(gie));
        return;
    }
    if (s_out != Out::Sent) {
        return;
    }
    if (s_gotGc) {
        s_gotGc = false;
        s_txId  = (uint8_t)((s_txId + 1u) & 7u);
        s_out   = Out::Done;
        return;
    }
    if (s_phyTx && s_txIsOurs && usSince(s_txStartUs) > CFG_PD_TX_MAX_US) {
        uint32_t gie;   /* no TX_END: the PHY back to receive, counted as a failed try */
        __asm volatile("csrr %0, 0x800" : "=r"(gie));
        __disable_irq();
        s_phyTx = s_txIsOurs = false;
        USBPD->PORT_CC1 &= (uint16_t)~CC_LVE;
        USBPD->PORT_CC2 &= (uint16_t)~CC_LVE;
        rxMode();
        __asm volatile("csrw 0x800, %0" : : "r"(gie));
        s_errCount++;
        s_awaitGc = true;
        s_txEndUs = micros() - CFG_PD_GC_WAIT_US - 1u;
    }
    if (s_awaitGc && usSince(s_txEndUs) > CFG_PD_GC_WAIT_US) {
        s_awaitGc = false;
        if (s_outTries < CFG_PD_RETRIES) {
            s_outTries++;
            s_out = Out::Queued;   /* same MessageID */
        } else {
            s_out = Out::Failed;
        }
    }
}

PA_COLD void send(uint8_t type, uint8_t ndo, const uint32_t *obj)
{
    const uint16_t h = header(type, ndo, s_txId);
    s_tx[0]          = (uint8_t)h;
    s_tx[1]          = (uint8_t)(h >> 8);
    memcpy(&s_tx[2], obj, (size_t)ndo * 4u);
    s_outLen   = (uint8_t)(2u + ndo * 4u);
    s_outTries = 0u;
    s_out      = Out::Queued;
    pump();
}

PA_COLD void ctrl(uint8_t type) { send(type, 0u, nullptr); }

PA_COLD void enter(St st, uint32_t timeoutMs)
{
    s_st        = st;
    s_stateMs   = millis();
    s_timeoutMs = timeoutMs;
}

PA_COLD void resetIds()
{
    s_txId      = 0u;
    s_lastRxId  = -1;
    s_out       = Out::Idle;
    s_awaitGc   = false;
    s_gotGc     = false;
}

PA_COLD void lose(uint8_t why)
{
    s_ok  = false;
    s_why = why;
    s_mv  = 5000u;
    s_ma  = 0u;
}

/* Every comparator on, pull-ups off, internal Rd off: the board has 5.1 k to ground on both lines (netlist
 * USB_CC1 / USB_CC2), a second Rd would halve it (RM 24.2.15 CC1_PD, reset value 1). */
PA_COLD void ccIdle()
{
    USBPD->PORT_CC1 = CC_CMP_22;
    USBPD->PORT_CC2 = CC_CMP_22;
}

PA_COLD void detach()
{
    NVIC_DisableIRQ(USBPD_IRQn);
    TIM6->CTLR1 &= (uint16_t)~TIM_CEN;
    s_gcArmed = false;
    s_phyTx   = false;
    USBPD->CONFIG  = PD_ALL_CLR;
    USBPD->CONFIG  = 0u;
    USBPD->CONTROL = 0u;
    s_qTail        = s_qHead;
    ccIdle();
    resetIds();
    s_cc      = 0u;
    s_ccCand  = 0u;
    s_rp      = RP_NONE;
    s_npdo    = 0u;
    s_pick    = 0u;
    s_resets  = 0u;
    s_rev     = kRevPd2;
    lose(W_NO_PD);
    s_ma = 0u;
    s_mv = 0u;
    enter(St::Detached, 0u);
}

PA_COLD void attach(uint8_t cc)
{
    s_cc       = cc;
    s_cmpPhase = 0u;
    s_ccSinceMs = millis();
    resetIds();
    USBPD->CONFIG = (uint16_t)((cc == 2u ? CC_SEL : 0u) | PD_DMA_EN | PD_FILT_ED);   /* RM 24.2.2: CC_SEL, DMA, input filter */
    rxMode();
    NVIC_EnableIRQ(USBPD_IRQn);
    lose(W_NO_PD);
    s_mv = 5000u;
    enter(St::WaitCaps, CFG_PD_WAIT_CAPS_MS);
}

/* No caps, no answer: a Hard Reset cuts VBUS, which is this board's only supply when the 24 V input is absent.
 * So on USB power alone the sink tries Soft_Reset instead (deviation from the spec's Hard Reset, see the report). */
PA_COLD void recover(uint8_t why)
{
    lose(why);
    if (s_resets >= CFG_PD_RESETS) {
        enter(St::Failed, 0u);
        return;
    }
    if (digitalRead(PIN_PSU_OK)) {
        uint32_t gie;
        __asm volatile("csrr %0, 0x800" : "=r"(gie));
        __disable_irq();
        const bool busy = s_phyTx || s_gcArmed;
        if (!busy) {
            s_txIsOurs = false;
            phySend(s_tx, 0u, UPD_HARD_RESET);   /* RM 24.2.7 TX_SEL: RST1 RST1 RST1 RST2 */
        }
        __asm volatile("csrw 0x800, %0" : : "r"(gie));
        if (busy) {
            return;   /* the state timer is still out: tried again next pass */
        }
        s_resets++;
        resetIds();
        s_hrOut = true;
        enter(St::WaitCaps, CFG_PD_HR_RECOVER_MS);
        return;
    }
    s_resets++;
    resetIds();
    ctrl(C_SOFT_RESET);
    enter(St::SoftReset, CFG_PD_SENDER_RESP_MS);
}

PA_COLD void request(uint8_t pos, bool pps)
{
    uint32_t rdo;
    if (pos == 0u) {
        /* Refused: vSafe5V, PDO 1, Capability Mismatch. Never another voltage. */
        uint32_t ma = (s_pdo[0] & 0x3FFu) * 10u;
        if (ma > CFG_PD_5V_MA) {
            ma = CFG_PD_5V_MA;
        }
        rdo     = (1u << 28) | (1u << 26) | (1u << 24) | ((ma / 10u) << 10) | (ma / 10u);
        s_reqMv = 5000u;
        s_reqMa = (uint16_t)ma;
    } else if (pps) {
        /* PPS RDO: position, No USB Suspend, output voltage in 20 mV, operating current in 50 mA */
        rdo     = ((uint32_t)pos << 28) | (1u << 24) | ((CFG_PD_MV / 20u) << 9) | (CFG_PD_MA / 50u);
        s_reqMv = CFG_PD_MV;
        s_reqMa = CFG_PD_MA;
    } else {
        /* Fixed RDO: position, No USB Suspend, operating and maximum current in 10 mA */
        rdo     = ((uint32_t)pos << 28) | (1u << 24) | ((CFG_PD_MA / 10u) << 10) | (CFG_PD_MA / 10u);
        s_reqMv = CFG_PD_MV;
        s_reqMa = CFG_PD_MA;
    }
    send(D_REQUEST, 1u, &rdo);
    s_afterWait = false;
    enter(St::WaitAccept, CFG_PD_SENDER_RESP_MS);
}

/* Source_Capabilities: a fixed 21 V PDO with 3 A or more first, else an SPR PPS APDO covering 21 V at 3 A. */
PA_COLD void onCaps(const Msg &m)
{
    const uint8_t ndo = (uint8_t)((m.hdr >> 12) & 7u);
    const uint8_t rev = (uint8_t)((m.hdr >> 6) & 3u);
    s_rev  = rev >= kRevPd3 ? kRevPd3 : kRevPd2;
    s_npdo = ndo;
    memcpy(s_pdo, m.obj, (size_t)ndo * 4u);
    uint8_t fixedPos = 0u, ppsPos = 0u;
    bool    has21    = false;
    for (uint8_t i = 0; i < ndo; i++) {
        const uint32_t p = s_pdo[i];
        if ((p >> 30) == 0u) {
            const uint32_t mv = ((p >> 10) & 0x3FFu) * 50u;
            if (mv == CFG_PD_MV) {
                has21 = true;
                if ((p & 0x3FFu) * 10u >= CFG_PD_MA && fixedPos == 0u) {
                    fixedPos = (uint8_t)(i + 1u);
                }
            }
        } else if ((p >> 28) == 0xCu) {   /* APDO, SPR PPS */
            const uint32_t maxMv = ((p >> 17) & 0xFFu) * 100u;
            const uint32_t minMv = ((p >> 8) & 0xFFu) * 100u;
            if (minMv <= CFG_PD_MV && CFG_PD_MV <= maxMv) {
                has21 = true;
                if ((p & 0x7Fu) * 50u >= CFG_PD_MA && ppsPos == 0u) {
                    ppsPos = (uint8_t)(i + 1u);
                }
            }
        }
    }
    s_ppsRefresh = false;
    if (fixedPos != 0u) {
        s_pick = fixedPos, s_pickPps = false;
    } else if (ppsPos != 0u) {
        s_pick = ppsPos, s_pickPps = true;
    } else {
        s_pick = 0u;
        lose(has21 ? W_LOW_I : W_NO_21V);   /* gate closes before the request goes out */
        Fault::raise(FAULT_PD_REFUSED, s_why, faultRuntimeSeverity(FAULT_PD_REFUSED));
        Debug::printf("\r\n  PD: refused, %s\r\n", kWhy[s_why]);
    }
    if (s_pick != 0u) {
        s_ok = false;   /* until PS_RDY */
    }
    request(s_pick, s_pickPps);
}

PA_COLD void notSupported() { ctrl(s_rev >= kRevPd3 ? C_NOT_SUPPORTED : C_REJECT); }

PA_COLD void onMsg(const Msg &m)
{
    const uint8_t type = (uint8_t)(m.hdr & 0x1Fu);
    const uint8_t ndo  = (uint8_t)((m.hdr >> 12) & 7u);
    const bool    ext  = (m.hdr & 0x8000u) != 0u;
    if (ext) {
        notSupported();
        return;
    }
    if (ndo != 0u) {
        if (type == D_SRC_CAP) {
            s_resets = 0u;
            onCaps(m);
        } else if (s_st == St::Ready) {
            notSupported();   /* Alert, VDM, BIST and the rest */
        }
        return;
    }
    switch (type) {
    case C_ACCEPT:
        if (s_st == St::WaitAccept) {
            enter(St::WaitPsRdy, CFG_PD_PS_TRANS_MS);
        } else if (s_st == St::SoftReset) {
            enter(St::WaitCaps, CFG_PD_WAIT_CAPS_MS);
        }
        break;
    case C_PS_RDY:
        if (s_st == St::WaitPsRdy) {
            s_mv  = s_reqMv;
            s_ma  = s_reqMa;
            s_ok  = s_pick != 0u;
            if (s_ok) {
                s_why = W_NONE;
            }
            s_ppsMs      = millis();
            s_ppsRefresh = false;
            enter(St::Ready, 0u);
        }
        break;
    case C_REJECT:
    case C_WAIT:
        if (s_st == St::WaitAccept) {
            if (s_ppsRefresh) {
                s_ppsRefresh = false;   /* the PPS contract stands; retry at the next refresh */
                s_ppsMs      = millis() - CFG_PD_PPS_REFRESH_MS + CFG_PD_SINK_REQ_MS;
                enter(St::Ready, 0u);
            } else if (type == C_WAIT) {
                enter(St::WaitAccept, CFG_PD_SINK_REQ_MS);   /* request again when it runs out */
                s_afterWait = true;
            } else {
                lose(W_REJECT);
                Fault::raise(FAULT_PD_REFUSED, s_why, faultRuntimeSeverity(FAULT_PD_REFUSED));
                enter(St::Ready, 0u);   /* still at vSafe5V or the old contract, no 21 V */
            }
        }
        break;
    case C_SOFT_RESET:
        resetIds();
        ctrl(C_ACCEPT);
        enter(St::WaitCaps, CFG_PD_WAIT_CAPS_MS);
        break;
    case C_GET_SNK_CAP: {
        /* vSafe5V (Higher Capability: needs more) and 21 V 3 A, fixed sink PDOs */
        const uint32_t snk[2] = {(1u << 29) | (100u << 10) | (CFG_PD_5V_MA / 10u),
                                 ((CFG_PD_MV / 50u) << 10) | (CFG_PD_MA / 10u)};
        send(D_SNK_CAP, 2u, snk);
        break;
    }
    case C_PING:
    case C_GOTOMIN:   /* only with GiveBack, which this sink never sets */
        break;
    default:
        if (s_st == St::Ready) {
            notSupported();
        }
        break;
    }
}

/* Comparator result of the level set on the last pass, then the next level. On the live line the 0.22 V read
 * is attach, 0.66 V and 1.23 V split the Rp advertisement (5.1 k: 0.41 / 0.92 / 1.68 V). */
void ccPoll(uint32_t now)
{
    if (s_cc == 0u) {
        const bool c1   = (USBPD->PORT_CC1 & PA_CC_AI) != 0u;
        const bool c2   = (USBPD->PORT_CC2 & PA_CC_AI) != 0u;
        const uint8_t l = c1 && !c2 ? 1u : (c2 && !c1 ? 2u : 0u);
        if (l == 0u || l != s_ccCand) {
            s_ccCand    = l;
            s_ccSinceMs = now;
            if (l != 0u) {
                enter(St::Attaching, 0u);
            } else if (s_st == St::Attaching) {
                enter(St::Detached, 0u);
            }
            return;
        }
        if ((uint32_t)(now - s_ccSinceMs) >= CFG_PD_ATTACH_MS) {
            attach(l);
        }
        return;
    }
    /* Attached: move the comparator only on a quiet bus, so a level read is not a BMC edge. */
    const bool quiet = !s_phyTx && !s_gcArmed && usSince(s_busUs) >= CFG_PD_CC_QUIET_MS * 1000u;
    const bool hi    = (port(s_cc) & PA_CC_AI) != 0u;
    if (s_cmpPhase == 0u && (hi || !quiet)) {
        s_ccSinceMs = now;   /* BMC traffic counts as present */
    }
    if (s_cmpPhase == 1u && quiet) {
        s_hi66 = hi;
    }
    if (s_cmpPhase == 2u && quiet) {
        s_hi123 = hi;
        s_rp    = s_hi123 ? RP_3A0 : (s_hi66 ? RP_1A5 : RP_DEF);
    }
    if ((uint32_t)(now - s_ccSinceMs) >= CFG_PD_DETACH_MS) {
        detach();
        Debug::printf("\r\n  PD: detached\r\n");
        return;
    }
    if (!quiet) {
        return;
    }
    static const uint16_t kCmp[3] = {CC_CMP_22, CC_CMP_66, CC_CMP_123};
    uint32_t gie;   /* the GoodCRC timer may start a send: never clear CC_LVE under it */
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    if (!s_phyTx && !s_gcArmed) {
        s_cmpPhase = (uint8_t)((s_cmpPhase + 1u) % 3u);
        port(s_cc) = kCmp[s_cmpPhase];
    }
    __asm volatile("csrw 0x800, %0" : : "r"(gie));
}

void timers()
{
    if (s_out == Out::Failed) {
        s_out = Out::Idle;
        if (s_st == St::Ready && !s_ppsRefresh) {
            return;   /* a reply that did not land; the source repeats or resets */
        }
        s_ppsRefresh = false;
        recover(W_TX_FAIL);
        return;
    }
    if (s_timeoutMs == 0u || msSince(s_stateMs) < s_timeoutMs) {
        return;
    }
    switch (s_st) {
    case St::WaitCaps:
        recover(W_NO_PD);
        break;
    case St::WaitAccept:
        if (s_afterWait) {
            request(s_pick, s_pickPps);
        } else {
            recover(W_TIMEOUT);
        }
        break;
    case St::WaitPsRdy:
    case St::SoftReset:
        recover(W_TIMEOUT);
        break;
    default:
        s_timeoutMs = 0u;
        break;
    }
}

/* PPS: the request is repeated within 10 s. PD3: only on SinkTxOk (Rp 3.0 A), held at most CFG_PD_PPS_TXNG_MAX_MS. */
void ppsKeepAlive(uint32_t now)
{
    if (s_st != St::Ready || !s_ok || !s_pickPps || s_out == Out::Queued || s_out == Out::Sent) {
        return;
    }
    if (msSince(s_ppsMs) < CFG_PD_PPS_REFRESH_MS) {
        s_ppsDeferMs = now;
        return;
    }
    if (s_rev >= kRevPd3 && s_rp != RP_3A0 && (uint32_t)(now - s_ppsDeferMs) < CFG_PD_PPS_TXNG_MAX_MS) {
        return;
    }
    s_ppsMs = now;
    request(s_pick, true);
    s_ppsRefresh = true;
}

/* 24 V input present: PSU_OK high from about 15 V (input divider). The output is then not on USB-C. */
bool onBarrel() { return digitalRead(PIN_PSU_OK) != 0; }

PA_COLD void cmdPd(uint8_t, char **)
{
    static const char *const kSt[] = {"detached", "attaching", "wait caps", "wait accept", "wait PS_RDY", "ready",
                                      "soft reset", "failed"};
    static const char *const kRp[] = {"-", "default", "1.5 A", "3.0 A"};
    char a[12], b[12], c[12];
    Debug::printf("  PD %s, CC%u, Rp %s, PD%u, 24 V in %s, VBUS %s\r\n", kSt[(uint8_t)s_st], (unsigned)s_cc,
                  kRp[s_rp], s_rev >= kRevPd3 ? 3u : 2u, onBarrel() ? "yes" : "no",
                  digitalRead(PIN_PD_OK) ? "yes" : "no");
    for (uint8_t i = 0; i < s_npdo; i++) {
        const uint32_t p = s_pdo[i];
        if ((p >> 30) == 0u) {
            Debug::printf("  %u fixed %s V %s A\r\n", (unsigned)(i + 1u),
                          Debug::fixed(a, sizeof(a), (int32_t)(((p >> 10) & 0x3FFu) * 5u), 2),
                          Debug::fixed(b, sizeof(b), (int32_t)(p & 0x3FFu), 2));
        } else if ((p >> 28) == 0xCu) {
            Debug::printf("  %u PPS %s-%s V %s A\r\n", (unsigned)(i + 1u),
                          Debug::fixed(a, sizeof(a), (int32_t)(((p >> 8) & 0xFFu) * 10u), 2),
                          Debug::fixed(b, sizeof(b), (int32_t)(((p >> 17) & 0xFFu) * 10u), 2),
                          Debug::fixed(c, sizeof(c), (int32_t)((p & 0x7Fu) * 5u), 2));
        } else {
            Debug::printf("  %u other %08lx\r\n", (unsigned)(i + 1u), (unsigned long)p);
        }
    }
    if (s_pick != 0u) {
        Debug::printf("  pick %u%s\r\n", (unsigned)s_pick, s_pickPps ? " PPS" : "");
    } else if (s_npdo != 0u) {
        Debug::printf("  refused: %s\r\n", kWhy[s_why]);
    }
    Debug::printf("  contract %s V %s A%s, output %s\r\n", Debug::fixed(a, sizeof(a), (int32_t)(s_mv / 10u), 2),
                  Debug::fixed(b, sizeof(b), (int32_t)(s_ma / 10u), 2), s_ok ? " OK" : "",
                  UsbPd::sourceGate() ? "blocked" : "allowed");
    if (!s_ok && s_why != W_NONE) {
        Debug::printf("  why: %s\r\n", kWhy[s_why]);
    }
    Debug::printf("  rx %lu tx %lu dup %lu drop %lu err %lu\r\n", (unsigned long)s_rxCount,
                  (unsigned long)s_txCount, (unsigned long)s_dupCount, (unsigned long)s_dropCount,
                  (unsigned long)s_errCount);
}

uint32_t s_protoMs;

/* A USB-C source is on: its protocol, ms apart. Without one (the 24 V jack) nothing of it runs. */
PA_COLD void attached(uint32_t now)
{
    if (s_hrIn || s_hrOut) {
        const bool in = s_hrIn;
        s_hrIn = s_hrOut = false;
        resetIds();
        s_rev = kRevPd2;
        lose(W_HARD_RESET);
        enter(St::WaitCaps, CFG_PD_HR_RECOVER_MS);
        if (in) {
            Debug::printf("\r\n  PD: hard reset\r\n");
        }
    }
    while (s_qTail != s_qHead) {
        onMsg(s_q[s_qTail & (CFG_PD_RXQ - 1u)]);
        s_qTail = (uint8_t)(s_qTail + 1u);
    }
    pump();
    timers();
    ppsKeepAlive(now);
}

}  // namespace

bool UsbPd::contractOk() { return s_ok; }

const char *UsbPd::sourceGate()
{
    if (s_ok || onBarrel()) {
        return nullptr;
    }
    if (s_cc == 0u && !digitalRead(PIN_PD_OK)) {
        return nullptr;   /* no USB-C at all: the board runs on the input below the PSU_OK threshold */
    }
    return "USB-C: no 21 V 3 A contract";
}

PA_COLD void UsbPd::begin()
{
    RCC_HBPeriphClockCmd(RCC_HBPeriph_USBPD, ENABLE);     /* RM RCC_HBPCENR bit 19 */
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM6, ENABLE);
    pinAlternate(PIN_USB_CC1, CFG_PD_CC_AF, GPIO_Mode_AF_PP, GPIO_Speed_Medium);   /* RM Table 9-10, AFIO clock on */
    pinAlternate(PIN_USB_CC2, CFG_PD_CC_AF, GPIO_Mode_AF_PP, GPIO_Speed_Medium);
    AFIO->PCFR1 |= AFIO_PCFR1_USBPD_CC_HVT;                /* RM 9.3.2.1: high-threshold CC input */

    /* TIM6 one-shot: CFG_PD_IFG_US from start to update, then it stops (OPM). URS: only overflow interrupts. */
    static_assert(CFG_HCLK_HZ % CFG_PD_TIM_HZ == 0u && CFG_HCLK_HZ / CFG_PD_TIM_HZ <= 65536u, "TIM6 prescaler");
    TIM6->CTLR1     = TIM_URS | TIM_OPM;
    TIM6->PSC       = (uint16_t)(CFG_HCLK_HZ / CFG_PD_TIM_HZ - 1u);
    TIM6->ATRLR     = (uint16_t)(CFG_PD_IFG_US * (CFG_PD_TIM_HZ / 1000000u) - 1u);
    TIM6->SWEVGR    = TIM_UG;   /* loads PSC; URS keeps it from interrupting */
    TIM6->INTFR     = (uint16_t)~TIM_UIF;
    TIM6->DMAINTENR = TIM_UIE;
    NVIC_EnableIRQ(TIM6_IRQn);

    USBPD->STATUS = BUF_ERR | IF_RX_BIT | IF_RX_BYTE | IF_RX_ACT | IF_RX_RESET | IF_TX_END;
    detach();
    s_pollMs = millis();
}

void UsbPd::task()
{
    const uint32_t now = millis();
    if ((uint32_t)(now - s_pollMs) >= CFG_PD_CC_POLL_MS) {
        s_pollMs = now;
        ccPoll(now);
    }
    if (s_cc == 0u) {
        s_hrIn = false;
    } else if (now != s_protoMs || s_hrIn || s_hrOut || s_qTail != s_qHead) {   /* its times are whole ms: not every pass, it runs from flash */
        s_protoMs = now;
        attached(now);
    }

    /* The contract went while the output runs on USB-C: everything off. */
    if (SourceEnable::cosOn()) {
        if (const char *why = sourceGate()) {
            SourceEnable::safe();
            Fault::raise(FAULT_PD_LOST, s_why, faultRuntimeSeverity(FAULT_PD_LOST));
            Debug::printf("\r\n  PD: output off, %s (%s)\r\n", why, kWhy[s_why]);
        }
    }
}

PA_COLD_DATA const Console::Cmd UsbPd::cmds[] = {
    {"pd", "pd: USB-C PD state, offers, contract", cmdPd},
};
const uint8_t UsbPd::kCmdCount = (uint8_t)(sizeof(UsbPd::cmds) / sizeof(UsbPd::cmds[0]));
