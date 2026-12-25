/*
 * board/Usb.cpp - S16: USB 3.0 SuperSpeed vendor device. Board notes in Usb.h.
 *
 * Sources: RM V1.7 chapter 27 (registers, cited by name); WCH EVT EXAM/USBSS/DEVICE/CH372Device V1.0.4
 * (ch32h417_usbss_device.c: init order, PHY register values, the link/LMP handler; ch32h417_usbss_it.c: EP0
 * flow and chain handling). The EVT's USB 2.0 fallback is left out: no USB 2.0 pair on this board.
 *
 * Control transfers use SETUP flow control (USB_CONTROL SETUP_FLOW, RM 27.2.1.1): the device answers NRDY until
 * it sends ERDY, so the interrupt only latches the SETUP packet and the request is served from task(), in flash.
 */
#include "pa_irq.h"
#include "board/Usb.h"

#include <string.h>

#include "board/Acq.h"
#include "board/CapModel.h"
#include "board/Logic.h"
#include "board_config.h"
#include "board_faults.h"
#include "board_info.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Fmt.h"
#include "system/Hal.h"
#include "pa_age.h"

namespace {

/* ---------------------------------------------------------------- registers the SDK header lacks */

/* EVT ch32h417_usbss_device.h; offsets past the SDK struct. */
inline volatile uint32_t &regU1ExitCfg() { return *(volatile uint32_t *)(USBSS_BASE + 0x34u); } /* LINK_U1_EXIT_CFG (EVT ch32h417.h) */
inline volatile uint32_t &regPhyCr() { return *(volatile uint32_t *)(USBSS_BASE + 0x1F8u); }     /* USBSS_PHY_CFG_CR */
inline volatile uint32_t &regPhyDat() { return *(volatile uint32_t *)(USBSS_BASE + 0x1FCu); }    /* USBSS_PHY_CFG_DAT */
inline volatile uint32_t &regEvtMod() { return *(volatile uint32_t *)0x5003C018u; }              /* USBSS_CFG_MOD, undocumented [I] */

constexpr uint32_t kIeRxSetFc  = 0x00020000u;   /* LINK_IE_RX_SET_FC, chip version 3 on (EVT ch32h417_usb.h) */
constexpr uint32_t kForcePm    = 0x20000000u;   /* LINK_LMP_PORT_CAP FORCE_PM (EVT) */
constexpr uint32_t kU1ExitTime = 1u << 9;       /* USBSS_U1_EXIT_TIME (EVT) */
constexpr uint16_t kPhyLowPwr  = 0x67C8u;       /* PHY reg 0x12 in U0; bit 9 cleared in U1/U2/U3 (EVT) */

/* LMP fields (USB 3.2 8.4.2; EVT names) */
constexpr uint32_t kLmpSubMask = 0xFu << 5, kLmpSetLinkFunc = 0x1u << 5, kLmpU2Inact = 0x2u << 5;
constexpr uint32_t kLmpPortCap = 0x4u << 5, kLmpPortCfg = 0x5u << 5, kLmpPortCfgRes = 0x6u << 5;
constexpr uint32_t kLmpSpeed = 1u << 9, kUpStream = 2u << 16, kNumHpBuf = 4u;

constexpr uint32_t kUsbCtrl = USBSS_UIE_TRANSFER | USBSS_UDIE_SETUP | USBSS_UDIE_STATUS | USBSS_DMA_EN | USBSS_SETUP_FLOW;

constexpr uint32_t kN      = CFG_ACQ_RING;
constexpr uint32_t kMask   = kN - 1u;
constexpr uint32_t kF      = CFG_USB_FRAME_SAMPLES;
constexpr uint32_t kCodesB = kF * 2u;
constexpr uint32_t kFlagsB = kF;
constexpr uint32_t kFrameB = CFG_USB_HDR_BYTES + kCodesB + kFlagsB;
constexpr uint32_t kLogicB = kF / 2u;   /* the logic lines, only while listening */
static_assert(kLogicB == CFG_USB_PKT, "one packet, the fourth and last chain of a frame (RM 27.2.3.4: 4)");
constexpr uint32_t kNsPerFrame = 1000000000u / CFG_ACQ_SPS;
static_assert(kN % kF == 0u && (kF & (kF - 1u)) == 0u, "frames never wrap the Acq ring");
static_assert(kCodesB % CFG_USB_PKT == 0u && kFlagsB % CFG_USB_PKT == 0u && CFG_USB_HDR_BYTES == CFG_USB_PKT,
              "whole packets only: a frame never ends a host read early");
static_assert(1000000000u % CFG_ACQ_SPS == 0u, "whole ns per frame");
static_assert(CFG_USB_FRESH_FRAMES > CFG_USB_LAP_MARGIN && CFG_USB_FRESH_FRAMES + kF < kN, "freshness window");
static_assert(kCodesB / CFG_USB_PKT <= CFG_USB_STREAM_BURST, "one chain per part");

/* ---------------------------------------------------------------- buffers (DTCM, the USBSS DMA reads and writes) */

uint8_t s_ep0[CFG_USB_EP0_BYTES] __attribute__((aligned(4)));
uint8_t s_hdr[CFG_USB_HDR_BYTES] __attribute__((aligned(4)));
uint32_t s_logic[kLogicB / 4u];   /* of the frame in flight */
uint8_t s_cmdRx[CFG_USB_CMD_BYTES + 1u] __attribute__((aligned(4)));   /* +1: a terminator after a full packet */
uint8_t s_reply[CFG_USB_REPLY_BUFS][CFG_USB_PKT] __attribute__((aligned(4)));   /* each holds one short packet */

/* ---------------------------------------------------------------- state */

enum class St : uint8_t { Off, PllWait, Up, ResetHold };
enum : uint32_t { kEvSetup = 1u, kEvRestart = 2u, kEvRecovery = 4u };

volatile St       s_st;
volatile uint32_t s_ev;            /* ISR -> task events */
volatile uint32_t s_setup[2];      /* the latched SETUP packet */
uint32_t          s_chip;          /* DBGMCU chip version: the RX_SET_FC path from 3 on (EVT) */
uint32_t          s_t0;            /* reset hold start (us), recovery (us), restart (ms) */
uint32_t          s_recovUs;
uint32_t          s_restartMs;
bool              s_restartDue;

volatile bool     s_cfg;           /* SET_CONFIGURATION 1 done */
volatile uint8_t  s_addrPend;      /* address to apply at the status stage, 0 = none */
volatile bool     s_lowPower;
volatile bool     s_u1, s_u2;
volatile uint8_t  s_link;          /* LINK_STATUS state field */
volatile uint32_t s_lmpOk, s_restarts, s_fails, s_fifoErr, s_setupLost, s_hotRst, s_warmRst, s_unknownEp;
bool              s_linkFaulted;

/* stream */
volatile bool     s_inflight;
volatile uint32_t s_ifUs;          /* micros() of the last chain release */
uint32_t          s_inflightN;     /* samples in the frame in flight, 0 = idle header */
uint32_t          s_inflightB;
uint32_t          s_deadline;      /* us: past this the frame's first sample was overwritten */
uint32_t          s_cur;           /* next acquisition frame to send */
uint32_t          s_run;
bool              s_haveRun, s_new;
uint32_t          s_seq, s_lostGap, s_lostTotal, s_idleMs;
bool              s_prevBad;
uint32_t          s_frames, s_samples, s_bad, s_idles;
uint64_t          s_bytes;

/* command channel */
volatile bool     s_cmdReady;
volatile uint16_t s_cmdLen;
volatile bool     s_replyBusy;
/* reply queue: buffers [s_rq, s_wq] hold text, s_wq is being filled, counters taken mod CFG_USB_REPLY_BUFS */
uint32_t          s_rq, s_wq;
uint16_t          s_rlen[CFG_USB_REPLY_BUFS];
uint32_t          s_cmds, s_teeDrop, s_replyBytes;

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

/* ---------------------------------------------------------------- hot: ITCM */

void phyWrite(uint8_t addr, uint16_t data)   /* EVT USBSS_PHY_Cfg, port 0 */
{
    regPhyCr()  = (1u << 23) | ((uint32_t)addr << 16) | data;
    regPhyDat() = 0x01u;
}

/* EVT USBSS_Device_Endp_Init: every endpoint back to its reset state, EP0 on s_ep0. */
void epInit()
{
    USBSSD->USB_CONTROL |= USBSS_USB_CLR_ALL;
    USBSSD->USB_CONTROL &= ~USBSS_USB_CLR_ALL;
    USBSSD->UEP_TX_EN    = USBSS_EP1_TX_EN | USBSS_EP2_TX_EN;
    USBSSD->UEP_RX_EN    = USBSS_EP2_RX_EN;
    USBSSD->UEP0_TX_CTRL = 0u;
    USBSSD->UEP0_RX_CTRL = 0u;
    USBSSD->UEP0_TX_DMA  = (uint32_t)s_ep0;
    USBSSD->UEP0_RX_DMA  = (uint32_t)s_ep0;
    USBSSD->EP1_TX.UEP_TX_CR = (uint8_t)CFG_USB_STREAM_BURST;   /* ERDY NUMP = the burst (RM 27.2.3.2) */
    USBSSD->EP2_TX.UEP_TX_CR = 1u;
    USBSSD->EP2_RX.UEP_RX_CR = 1u;
    s_cfg       = false;
    s_addrPend  = 0u;
    s_inflight  = false;
    s_replyBusy = false;
    s_cmdReady  = false;
}

/* EVT USBSS_Reset_Init(ENABLE): after a hot or warm reset. */
void resetInit()
{
    USBSSD->USB_CONTROL |= USBSS_FORCE_RST;
    USBSSD->USB_STATUS  = USBSS_UIF_TRANSFER;
    USBSSD->USB_CONTROL = kUsbCtrl;
    epInit();
    s_u1 = s_u2 = false;
}

/* EVT USBSS_LINK_Handle, upstream port only. One event per entry, like the EVT: the line stays up for the rest. */
void linkIsr()
{
    USBSSD_TypeDef *const l = USBSSD;
    const uint32_t state = l->LINK_STATUS & LINK_STATE_MASK;
    const uint32_t f     = l->LINK_INT_FLAG;

    if (s_chip >= 3u && (f & kIeRxSetFc)) {
        l->LINK_INT_FLAG = kIeRxSetFc;
        if (l->LINK_LMP_PORT_CAP & kForcePm) {
            l->LINK_CFG |= LINK_U1_ALLOW | LINK_U2_ALLOW;
        } else {
            l->LINK_CFG &= ~(LINK_U1_ALLOW | LINK_U2_ALLOW);
        }
    }
    if (f & LINK_IF_STATE_CHG) {
        l->LINK_INT_FLAG = LINK_IF_STATE_CHG;
        s_link           = (uint8_t)(state >> 8);
        switch (state) {
        case LINK_STATE_RXDET:
            s_u1 = s_u2 = false;
            break;
        case LINK_STATE_RECOVERY:
            if (s_lowPower) {
                s_lowPower = false;
                s_recovUs  = micros();
                s_ev |= kEvRecovery;   /* PHY reg 0x12 back after CFG_USB_RECOVERY_US, from task() */
            }
            break;
        case LINK_STATE_DISABLE:
            l->LINK_CTRL &= ~LINK_GO_DISABLED;
            s_ev |= kEvRestart;        /* training failed: no USB 2.0 to fall back to, start over */
            break;
        case LINK_STATE_U1:
        case LINK_STATE_U2:
        case LINK_STATE_U3:
            s_lowPower = true;
            phyWrite(0x12u, (uint16_t)(kPhyLowPwr & ~(1u << 9)));
            break;
        case LINK_STATE_HOTRST:
            s_hotRst++;
            resetInit();
            l->LINK_CTRL &= ~LINK_HOT_RESET;
            break;
        case LINK_STATE_INACTIVE:
            s_ev |= kEvRestart;
            break;
        default:
            break;
        }
    } else if (f & LINK_IF_TERM_PRES) {
        l->LINK_INT_FLAG = LINK_IF_TERM_PRES;
        s_cfg            = false;
    } else if (f & LINK_IF_RX_LMP_TOUT) {   /* port configuration timed out: back to Rx.Detect */
        l->LINK_INT_FLAG = LINK_IF_RX_LMP_TOUT;
        l->LINK_CTRL |= LINK_GO_DISABLED;
        l->LINK_CTRL |= LINK_GO_RX_DET;
    } else if (f & LINK_IF_TX_LMP) {        /* our Port Capability LMP */
        l->LINK_INT_FLAG     = LINK_IF_TX_LMP;
        l->LINK_LMP_TX_DATA0 = kLmpSpeed | kLmpPortCap;
        l->LINK_LMP_TX_DATA1 = kUpStream | kNumHpBuf;
        l->LINK_LMP_TX_DATA2 = 0u;
    } else if (f & LINK_IF_RX_LMP) {
        l->LINK_INT_FLAG = LINK_IF_RX_LMP;
        const uint32_t d0 = l->LINK_LMP_RX_DATA0;
        const uint32_t sub = d0 & kLmpSubMask;
        if (sub == kLmpPortCfg && (l->LINK_LMP_PORT_CAP & LINK_LMP_RX_CAP_VLD)) {
            l->LINK_LMP_TX_DATA0 = kLmpSpeed | kLmpPortCfgRes;
            l->LINK_LMP_TX_DATA1 = 0u;
            l->LINK_LMP_TX_DATA2 = 0u;
            l->LINK_LMP_PORT_CAP |= LINK_LMP_TX_CAP_VLD;
            s_lmpOk++;
            s_fails = 0u;
        } else if (sub == kLmpU2Inact) {
            l->LINK_U2_INACT_TIMER = (uint8_t)((d0 >> 9) & 0xFFu);
        } else if (sub == kLmpSetLinkFunc && s_chip < 3u) {
            if (d0 & (0x02u << 9)) {
                l->LINK_CFG |= LINK_U1_ALLOW | LINK_U2_ALLOW;
                s_u1 = s_u2 = true;
            } else {
                l->LINK_CFG &= ~(LINK_U1_ALLOW | LINK_U2_ALLOW);
                s_u1 = s_u2 = false;
            }
        }
    } else if (f & LINK_IF_WARM_RST) {
        l->LINK_INT_FLAG = LINK_IF_WARM_RST;
        if (l->LINK_STATUS & LINK_RX_WARM_RST) {
            s_warmRst++;
            resetInit();
            l->LINK_CTRL |= LINK_GO_DISABLED;
            (void)l->LINK_CTRL;   /* read back: the pulse reaches the link layer (EVT: 4 NOPs) [I] */
            (void)l->LINK_CTRL;
            l->LINK_CTRL &= ~LINK_GO_DISABLED;
        }
    }
}

/* EVT USBSS_IRQHandler, cut to latching: requests are served in task(). */
void usbIsr()
{
    const uint32_t st = USBSSD->USB_STATUS;

    if (st & (USBSS_UIF_FIFO_RXOV | USBSS_UIF_FIFO_TXOV)) {
        USBSSD->USB_STATUS = st & (USBSS_UIF_FIFO_RXOV | USBSS_UIF_FIFO_TXOV);
        s_fifoErr++;
    }
    if ((st & USBSS_UDIF_SETUP) && !(st & USBSS_UDIF_STATUS)) {
        const volatile uint32_t *w = (const volatile uint32_t *)s_ep0;
        if (s_ev & kEvSetup) {
            s_setupLost++;
        }
        s_setup[0] = w[0];
        s_setup[1] = w[1];
        s_ev |= kEvSetup;
        USBSSD->USB_STATUS = USBSS_UDIF_SETUP;
    } else if (st & USBSS_UDIF_STATUS) {
        USBSSD->USB_STATUS = USBSS_UDIF_STATUS;
        if (s_addrPend) {   /* SET_ADDRESS takes effect after its status stage */
            USBSSD->USB_CONTROL = (USBSSD->USB_CONTROL & 0x00FFFFFFu) | ((uint32_t)s_addrPend << 24);
            s_addrPend          = 0u;
        }
        USBSSD->UEP0_TX_CTRL = 0u;
        USBSSD->UEP0_RX_CTRL = 0u;
    } else if (st & USBSS_UIF_TRANSFER) {
        const uint32_t ep = (st & USBSS_EP_ID_MASK) >> 8;
        if (st & USBSS_EP_DIR_MASK) {   /* IN */
            if (ep == 0u) {               /* data stage sent (one packet): ready for the status stage */
                USBSSD->UEP0_TX_CTRL = USBSS_EP0_TX_DPH;
                USBSSD->UEP0_RX_CTRL = USBSS_EP0_RX_ERDY | USBSS_EP0_RX_ACK;
            } else if (ep == 1u) {
                USBSSD->EP1_TX.UEP_TX_CHAIN_ST |= USBSS_EP_TX_CHAIN_IF;
                s_ifUs = micros();
            } else if (ep == 2u) {
                USBSSD->EP2_TX.UEP_TX_CHAIN_ST |= USBSS_EP_TX_CHAIN_IF;
                s_replyBusy = false;
            } else {
                s_unknownEp++;
            }
        } else {                          /* OUT */
            if (ep == 0u) {               /* SET_SEL data: ready for the status stage */
                USBSSD->UEP0_RX_CTRL = USBSS_EP0_RX_ERDY | USBSS_EP0_RX_ACK;
            } else if (ep == 2u) {
                s_cmdLen = USBSSD->EP2_RX.UEP_RX_CHAIN_LEN & 0x7FFu;
                USBSSD->EP2_RX.UEP_RX_CHAIN_ST |= USBSS_EP_RX_CHAIN_IF;
                s_cmdReady = true;        /* NRDY until task() re-arms: the host waits, nothing lost */
            } else {
                s_unknownEp++;
            }
        }
    }
}

/* Arm one chain on EP1 IN: n packets from p, the last one 'last' bytes (RM 27.2.3.7-27.2.3.11). */
inline void chain(const void *p, uint8_t n, uint16_t last)
{
    volatile USBSS_EP_TX_TypeDef &e = USBSSD->EP1_TX;
    e.UEP_TX_DMA            = (uint32_t)p;
    e.UEP_TX_DMA_OFS        = (uint16_t)CFG_USB_PKT;
    e.UEP_TX_CHAIN_LEN      = last;
    e.UEP_TX_CHAIN_EXP_NUMP = n;   /* enables the chain */
}

void sendFrame(const Acq::View &v, uint32_t first, uint32_t count, uint16_t hdrBytes, const int32_t *corr = nullptr, bool move = false, uint8_t marks = 0u, const StreamCorr::Ends &ends = {}, uint8_t lines = 0u)
{
    Usb::Hdr &h  = *(Usb::Hdr *)s_hdr;
    h.magic      = CFG_USB_MAGIC;
    h.proto      = CFG_USB_PROTO;
    h.hdrBytes   = hdrBytes;
    h.frameBytes = count ? kFrameB + (lines ? kLogicB : 0u) : hdrBytes;
    h.seq        = s_seq++;
    h.run        = v.run;
    h.first      = first;
    h.count      = (uint16_t)count;
    h.flags      = (uint16_t)((v.range & Usb::kRangeMask) | (v.on ? (uint32_t)Usb::kOn : 0u) | (s_prevBad ? (uint32_t)Usb::kPrevBad : 0u) | (uint32_t)lines << 8);
    h.lostGap    = s_lostGap;
    h.lostTotal  = s_lostTotal;
    h.acqDrops   = v.drops;
    h.sps        = CFG_ACQ_SPS;
    h.tUs        = micros();
    h.lag        = v.lag;
    h.corrNa     = 0;
    h.ends       = {};
    h.g24[0] = h.g24[1] = h.g24[2] = 0u;
    if (corr != nullptr) {
        Usb::setCorr(h, corr[0], corr[1], move, marks, ends);
    }
    h.codesOff   = CFG_USB_HDR_BYTES;
    h.flagsOff   = CFG_USB_HDR_BYTES + kCodesB;
    s_prevBad    = false;
    s_lostGap    = 0u;
    s_inflightN  = count;
    s_inflightB  = h.frameBytes;
    s_inflight   = true;
    Crit c;
    chain(s_hdr, 1u, hdrBytes);
    if (count) {
        const uint32_t at = first & kMask;
        chain(Acq::codeRing() + at, (uint8_t)(kCodesB / CFG_USB_PKT), (uint16_t)CFG_USB_PKT);
        chain(Acq::flagRing() + at, (uint8_t)(kFlagsB / CFG_USB_PKT), (uint16_t)CFG_USB_PKT);
        if (lines) {
            chain(s_logic, 1u, (uint16_t)CFG_USB_PKT);
        }
    }
}

/* The data path, every task() pass while configured. */
void streamTask()
{
    if (s_inflight) {
        const uint8_t tx = USBSSD->EP1_TX.UEP_TX_ST;
        if (tx & (USBSS_EP_TX_INT_FLAG | USBSS_EP_TX_CHAIN_EN_MASK)) {
            return;   /* the host has not taken it all yet */
        }
        s_inflight = false;
        s_frames++;
        s_bytes += s_inflightB;
        if (s_inflightN) {
            if ((int32_t)(s_ifUs - s_deadline) > 0) {   /* sent after its data was overwritten */
                s_bad++;
                s_prevBad = true;
                s_lostGap += s_inflightN;
                s_lostTotal += s_inflightN;
            } else {
                s_samples += s_inflightN;
            }
        } else {
            s_idles++;
        }
    }

    Acq::View v;
    Acq::view(v);
    if (!v.on) {
        s_haveRun = false;
        if (msSince(s_idleMs) >= CFG_USB_IDLE_MS) {
            s_idleMs = millis();
            sendFrame(v, 0u, 0u, (uint16_t)CFG_USB_IDLE_BYTES);
        }
        return;
    }
    const uint32_t from = (v.from + kF - 1u) & ~(kF - 1u);
    if (!s_haveRun || v.run != s_run) {
        s_haveRun = true;
        s_run     = v.run;
        s_cur     = from;
        if (s_new && (int32_t)(from + kN - v.dma) < (int32_t)CFG_USB_FRESH_FRAMES) {
            s_cur = (v.done & ~(kF - 1u)) - kF;   /* opened in the middle of a run: from now on, nothing is lost */
        }
        s_new = false;
    }
    if (before(s_cur, from)) {   /* Acq skipped ahead: those frames were never processed */
        s_lostGap += from - s_cur;
        s_lostTotal += from - s_cur;
        s_cur = from;
    }
    if (before(v.done, s_cur + kF)) {
        return;   /* not processed yet */
    }
    uint32_t room = s_cur + kN - v.dma;   /* frames until the DMA overwrites the first sample */
    if ((int32_t)room < (int32_t)CFG_USB_FRESH_FRAMES) {   /* host was slow: jump to the newest whole frame */
        const uint32_t newest = (v.done & ~(kF - 1u)) - kF;
        if (before(s_cur, newest)) {
            s_lostGap += newest - s_cur;
            s_lostTotal += newest - s_cur;
            s_cur = newest;
            room  = s_cur + kN - v.dma;
        }
        if ((int32_t)room < (int32_t)CFG_USB_FRESH_FRAMES) {
            return;   /* the reader itself is behind: Acq counts that */
        }
    }
    int32_t               corr[2];
    uint8_t                  marks = 0u;
    StreamCorr::Ends      ends{};
    static int32_t        s_ref = StreamCorr::kNone;
    const StreamCorr::Got got = CapModel::streamCorr(s_cur, s_seq, v.done, corr[0], corr[1], marks, ends, s_ref);
    if (got == StreamCorr::Got::Wait) {
        return;   /* the capacitor model's step over its end comes within 1 ms */
    }
    const uint32_t *logic = nullptr;
    const uint8_t  lines = Logic::stream(v.run, s_cur, logic);
    if (lines) {
        LogicTap::bytes(logic, kLogicB / 8u, lines, s_logic);
    }
    s_deadline = micros() + (room - CFG_USB_LAP_MARGIN) * kNsPerFrame / 1000u;
    sendFrame(v, s_cur, kF, (uint16_t)CFG_USB_HDR_BYTES, got != StreamCorr::Got::No ? corr : nullptr, got == StreamCorr::Got::Move, marks, ends, lines);
    s_cur += kF;
}

}  // namespace

extern "C" void USBSS_IRQHandler(void) PA_IRQ;
extern "C" void USBSS_IRQHandler(void) { usbIsr(); }
extern "C" void USBSS_LINK_IRQHandler(void) PA_IRQ;
extern "C" void USBSS_LINK_IRQHandler(void) { linkIsr(); }

/* ================================================================ cold: flash (PA_COLD) */

namespace {

/* ---------------------------------------------------------------- descriptors */

enum : uint8_t { kStrLang, kStrManu, kStrProd, kStrSerial, kStrCount };

PA_COLD_DATA const uint8_t kDevDesc[18] = {
    18, 0x01, 0x00, 0x03,   /* USB 3.0 */
    0x00, 0x00, 0x00,       /* class per interface */
    9,                      /* EP0 512 B (2^9), SuperSpeed */
    (uint8_t)CFG_USB_VID, (uint8_t)(CFG_USB_VID >> 8), (uint8_t)CFG_USB_PID, (uint8_t)(CFG_USB_PID >> 8),
    (uint8_t)CFG_USB_BCD_DEVICE, (uint8_t)(CFG_USB_BCD_DEVICE >> 8),
    kStrManu, kStrProd, kStrSerial, 1,
};

#define PA_EP(addr, burst) 7, 0x05, (addr), 0x02, 0x00, 0x04, 0x00, /* bulk 1024 B */ \
                           6, 0x30, (uint8_t)((burst) - 1u), 0x00, 0x00, 0x00   /* SS companion */
PA_COLD_DATA const uint8_t kCfgDesc[] = {
    9, 0x02, 57, 0, 1, 1, 0, 0xC0, 0,   /* one interface, self-powered (24 V), 0 mA from VBUS */
    9, 0x04, 0, 0, 3, 0xFF, 0x00, 0x00, 0,   /* interface 0, vendor; NCM goes in as interfaces 1-2 later */
    PA_EP(0x81u, CFG_USB_STREAM_BURST),
    PA_EP(0x02u, 1u),
    PA_EP(0x82u, 1u),
};
static_assert(sizeof(kCfgDesc) == 57u, "wTotalLength");

/* BOS: USB 2.0 extension, SuperSpeed capability (SS only, full function at SS), MS OS 2.0 platform capability. */
PA_COLD_DATA const uint8_t kBos[] = {
    5, 0x0F, 50, 0, 3,
    7, 0x10, 0x02, 0x00, 0x00, 0x00, 0x00,
    10, 0x10, 0x03, 0x00, 0x08, 0x00, 0x03, 0x0A, 0xFF, 0x07,
    28, 0x10, 0x05, 0x00,
    0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C, 0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F,   /* MS OS 2.0 UUID */
    0x00, 0x00, 0x03, 0x06,   /* Windows 8.1 on */
    162, 0, (uint8_t)CFG_USB_MS_VENDOR, 0,
};
static_assert(sizeof(kBos) == 50u, "BOS wTotalLength");

/* MS OS 2.0 descriptor set: whole device WinUSB, DeviceInterfaceGUIDs {AB3690B1-0C69-47DB-BB59-E79C17B6E569}. */
PA_COLD_DATA const uint8_t kMsOs20[162] = {
    0x0A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x06, 0xA2, 0x00, 0x14, 0x00, 0x03, 0x00, 0x57, 0x49,
    0x4E, 0x55, 0x53, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x84, 0x00,
    0x04, 0x00, 0x07, 0x00, 0x2A, 0x00, 0x44, 0x00, 0x65, 0x00, 0x76, 0x00, 0x69, 0x00, 0x63, 0x00,
    0x65, 0x00, 0x49, 0x00, 0x6E, 0x00, 0x74, 0x00, 0x65, 0x00, 0x72, 0x00, 0x66, 0x00, 0x61, 0x00,
    0x63, 0x00, 0x65, 0x00, 0x47, 0x00, 0x55, 0x00, 0x49, 0x00, 0x44, 0x00, 0x73, 0x00, 0x00, 0x00,
    0x50, 0x00, 0x7B, 0x00, 0x41, 0x00, 0x42, 0x00, 0x33, 0x00, 0x36, 0x00, 0x39, 0x00, 0x30, 0x00,
    0x42, 0x00, 0x31, 0x00, 0x2D, 0x00, 0x30, 0x00, 0x43, 0x00, 0x36, 0x00, 0x39, 0x00, 0x2D, 0x00,
    0x34, 0x00, 0x37, 0x00, 0x44, 0x00, 0x42, 0x00, 0x2D, 0x00, 0x42, 0x00, 0x42, 0x00, 0x35, 0x00,
    0x39, 0x00, 0x2D, 0x00, 0x45, 0x00, 0x37, 0x00, 0x39, 0x00, 0x43, 0x00, 0x31, 0x00, 0x37, 0x00,
    0x42, 0x00, 0x36, 0x00, 0x45, 0x00, 0x35, 0x00, 0x36, 0x00, 0x39, 0x00, 0x7D, 0x00, 0x00, 0x00,
    0x00, 0x00,
};

PA_COLD_DATA const char kManu[] = "PowerAnalyzer";   /* OWNER: set the maker's name */
PA_COLD_DATA const char kProd[] = BOARD_PRODUCT;
PA_COLD_DATA const char kFmtSer[] = "%08lX%08lX%08lX";

/* ---------------------------------------------------------------- standard requests (USB 3.2 chapter 9) */

enum : uint8_t {
    kGetStatus = 0, kClearFeature = 1, kSetFeature = 3, kSetAddress = 5, kGetDescriptor = 6, kGetConfiguration = 8,
    kSetConfiguration = 9, kGetInterface = 10, kSetInterface = 11, kSetSel = 48, kSetIsochDelay = 49,
};
enum : uint8_t { kDescDevice = 1, kDescConfig = 2, kDescString = 3, kDescBos = 15 };
enum : uint8_t { kFeatHalt = 0, kFeatU1 = 48, kFeatU2 = 49 };

PA_COLD uint16_t strDesc(uint8_t idx)
{
    uint16_t n = 2u;
    if (idx == kStrLang) {
        s_ep0[2] = 0x09u;
        s_ep0[3] = 0x04u;
        n        = 4u;
    } else {
        char ser[25];
        const char *s = nullptr;
        if (idx == kStrManu) {
            s = kManu;
        } else if (idx == kStrProd) {
            s = kProd;
        } else if (idx == kStrSerial) {
            uint32_t u[3];
            Hal::uid(u);
            Fmt::format(ser, sizeof(ser), kFmtSer, (unsigned long)u[0], (unsigned long)u[1], (unsigned long)u[2]);
            s = ser;
        } else {
            return 0u;
        }
        for (; *s && n + 2u <= 254u; s++) {
            s_ep0[n++] = (uint8_t)*s;
            s_ep0[n++] = 0u;
        }
    }
    s_ep0[0] = (uint8_t)n;
    s_ep0[1] = kDescString;
    return n;
}

PA_COLD uint16_t copyDesc(const uint8_t *d, uint16_t n)
{
    memcpy(s_ep0, d, n);
    return n;
}

/* Clear a halt (or reset an endpoint after SET_CONFIGURATION): EVT USBSS_Endp_Clear_Feature. */
PA_COLD void epClear(uint8_t addr)
{
    if (addr == 0x81u) {
        USBSSD->EP1_TX.UEP_TX_CR = USBSS_EP_TX_CLR | USBSS_EP_TX_CHAIN_CLR | (uint8_t)CFG_USB_STREAM_BURST;
        s_inflight = false;
    } else if (addr == 0x82u) {
        USBSSD->EP2_TX.UEP_TX_CR = USBSS_EP_TX_CLR | USBSS_EP_TX_CHAIN_CLR | 1u;
        s_replyBusy = false;
    } else if (addr == 0x02u) {
        USBSSD->EP2_RX.UEP_RX_CR = USBSS_EP_RX_CLR | USBSS_EP_RX_CHAIN_CLR | 1u;
        s_cmdReady = false;
        USBSSD->EP2_RX.UEP_RX_DMA            = (uint32_t)s_cmdRx;
        USBSSD->EP2_RX.UEP_RX_CHAIN_MAX_NUMP = 1u;
    }
}

PA_COLD bool epHalted(uint8_t addr)
{
    if (addr == 0x81u) return (USBSSD->EP1_TX.UEP_TX_CR & USBSS_EP_TX_HALT) != 0u;
    if (addr == 0x82u) return (USBSSD->EP2_TX.UEP_TX_CR & USBSS_EP_TX_HALT) != 0u;
    if (addr == 0x02u) return (USBSSD->EP2_RX.UEP_RX_CR & USBSS_EP_RX_HALT) != 0u;
    return false;
}

PA_COLD bool epHalt(uint8_t addr)
{
    if (addr == 0x81u) {
        USBSSD->EP1_TX.UEP_TX_CR |= USBSS_EP_TX_HALT;
    } else if (addr == 0x82u) {
        USBSSD->EP2_TX.UEP_TX_CR |= USBSS_EP_TX_HALT;
    } else if (addr == 0x02u) {
        USBSSD->EP2_RX.UEP_RX_CR |= USBSS_EP_RX_HALT;
    } else {
        return addr == 0x00u;
    }
    return true;
}

PA_COLD void configured(bool on)
{
    if (on) {
        epClear(0x81u);
        epClear(0x82u);
        epClear(0x02u);   /* arms the command OUT */
        s_new = true;
        s_haveRun = false;
        s_prevBad = false;
        s_seq = s_lostGap = s_lostTotal = 0u;
        s_frames = s_samples = s_bad = s_idles = 0u;
        s_bytes  = 0u;
        s_rq = s_wq = 0u;
        s_rlen[0] = 0u;
        s_idleMs = millis() - CFG_USB_IDLE_MS;
    }
    s_cfg = on;
}

/* One SETUP, served while the host waits in flow control. EP0 flow as in the EVT ch32h417_usbss_it.c. */
PA_COLD void serveSetup()
{
    uint32_t w0, w1;
    {
        Crit c;
        w0 = s_setup[0];
        w1 = s_setup[1];
        s_ev &= ~kEvSetup;
    }
    const uint8_t  type  = (uint8_t)w0;
    const uint8_t  req   = (uint8_t)(w0 >> 8);
    const uint16_t value = (uint16_t)(w0 >> 16);
    const uint16_t index = (uint16_t)w1;
    const uint16_t wlen  = (uint16_t)(w1 >> 16);
    const uint8_t  recip = type & 0x1Fu;
    uint16_t       len   = 0u;
    bool           ok    = true;

    if ((type & 0x60u) == 0x40u) {   /* vendor: the MS OS 2.0 descriptor set */
        ok = type == 0xC0u && req == CFG_USB_MS_VENDOR && index == 7u;
        if (ok) {
            len = copyDesc(kMsOs20, sizeof(kMsOs20));
        }
    } else if ((type & 0x60u) != 0u) {
        ok = false;
    } else {
        switch (req) {
        case kGetDescriptor:
            switch ((uint8_t)(value >> 8)) {
            case kDescDevice: len = copyDesc(kDevDesc, sizeof(kDevDesc)); break;
            case kDescConfig: len = copyDesc(kCfgDesc, sizeof(kCfgDesc)); break;
            case kDescBos:    len = copyDesc(kBos, sizeof(kBos)); break;
            case kDescString: len = strDesc((uint8_t)value); ok = len != 0u; break;
            default:          ok = false; break;   /* no device qualifier: SuperSpeed only */
            }
            break;
        case kSetAddress:
            s_addrPend = (uint8_t)(value & 0x7Fu);
            break;
        case kGetConfiguration:
            s_ep0[0] = s_cfg ? 1u : 0u;
            len      = 1u;
            break;
        case kSetConfiguration:
            ok = value <= 1u;
            if (ok) {
                configured(value == 1u);
            }
            break;
        case kGetInterface:
            s_ep0[0] = 0u;
            len      = 1u;
            ok       = index == 0u;
            break;
        case kSetInterface:
            ok = index == 0u && value == 0u;
            break;
        case kGetStatus:
            s_ep0[0] = 0u;
            s_ep0[1] = 0u;
            len      = 2u;
            if (recip == 0u) {
                s_ep0[0] = (uint8_t)(0x01u | (s_u1 ? 0x04u : 0u) | (s_u2 ? 0x08u : 0u));   /* self-powered */
            } else if (recip == 2u) {
                s_ep0[0] = epHalted((uint8_t)index) ? 1u : 0u;
            }
            break;
        case kClearFeature:
        case kSetFeature:
            if (recip == 2u && value == kFeatHalt) {
                if (req == kClearFeature) {
                    epClear((uint8_t)index);
                } else {
                    ok = epHalt((uint8_t)index);
                }
            } else if (recip == 0u && (value == kFeatU1 || value == kFeatU2)) {
                ok = s_cfg || req == kClearFeature;   /* accepted; U1/U2 stay with the link (EVT does the same) */
            } else if (recip == 1u) {
                ok = true;   /* function suspend: nothing to do */
            } else {
                ok = false;
            }
            break;
        case kSetSel:          /* 6 bytes of exit latencies: taken, not used */
        case kSetIsochDelay:   /* no isochronous endpoints */
            break;
        default:
            ok = false;
            break;
        }
    }

    if (!ok) {
        USBSSD->UEP0_TX_CTRL = USBSS_EP0_TX_STALL;
        USBSSD->UEP0_RX_CTRL = USBSS_EP0_RX_ERDY | USBSS_EP0_RX_STALL;
        return;
    }
    if (type & 0x80u) {   /* IN: one data packet, then the status stage (descriptors all fit in 512 B) */
        if (len > wlen) {
            len = wlen;
        }
        if (len == 0u) {
            USBSSD->UEP0_RX_CTRL = USBSS_EP0_RX_ERDY | USBSS_EP0_RX_ACK;
        } else {
            USBSSD->UEP0_TX_CTRL = USBSS_EP0_TX_DPH | len;
            USBSSD->UEP0_TX_CTRL |= USBSS_EP0_TX_ERDY;
        }
    } else if (wlen == 0u) {
        USBSSD->UEP0_TX_CTRL = USBSS_EP0_TX_DPH;
        USBSSD->UEP0_TX_CTRL |= USBSS_EP0_TX_ERDY;
        USBSSD->UEP0_RX_CTRL = USBSS_EP0_RX_ERDY | USBSS_EP0_RX_ACK;
    } else {
        USBSSD->UEP0_RX_CTRL = USBSS_EP0_RX_ERDY | USBSS_EP0_RX_ACK;   /* OUT data (SET_SEL) */
    }
}

/* ---------------------------------------------------------------- bring-up (EVT USBSS_Device_Init) */

PA_COLD void linkInit()
{
    USBSSD->LINK_CFG  = LINK_RX_EQ_EN | LINK_TX_DEEMPH_MASK | LINK_PHY_RESET;
    USBSSD->LINK_CTRL = LINK_P2_MODE | LINK_GO_DISABLED;
    USBSSD->LINK_CFG  = LINK_RX_EQ_EN | LINK_TX_DEEMPH_MASK | LINK_LTSSM_MODE | LINK_TOUT_MODE;
    USBSSD->LINK_LPM_CR |= LINK_LPM_EN;
    USBSSD->LINK_CFG |= LINK_RX_TERM_EN;
    regU1ExitCfg() |= kU1ExitTime;
    USBSSD->LINK_INT_CTRL = LINK_IE_TX_LMP | LINK_IE_RX_LMP | LINK_IE_RX_LMP_TOUT | LINK_IE_STATE_CHG |
                            LINK_IE_WARM_RST | LINK_IE_TERM_PRES | (s_chip >= 3u ? kIeRxSetFc : 0u);
    USBSSD->LINK_CTRL           = LINK_P2_MODE;
    USBSSD->LINK_U1_WKUP_TMR    = 120u;
    USBSSD->LINK_U1_WKUP_FILTER = 50u;
    USBSSD->LINK_U2_WKUP_FILTER = 0u;
    USBSSD->LINK_U3_WKUP_FILTER = 0u;
    USBSSD->USB_CONTROL |= USBSS_FORCE_RST;
    USBSSD->USB_STATUS  = USBSS_UIF_TRANSFER;
    USBSSD->USB_CONTROL = kUsbCtrl;
    /* EVT USBSS_CFG_MOD: PHY tuning, values from WCH, not in the RM [I] */
    phyWrite(0x03u, 0x7C12u);
    phyWrite(0x0Du, 0x79AAu);
    phyWrite(0x15u, 0x4430u);
    phyWrite(0x13u, 0x0010u);
    phyWrite(0x11u, 0x0501u);
    regEvtMod() = 0xB0054000u;
    s_lowPower = false;
    s_u1 = s_u2 = false;
    s_ev &= ~(kEvRestart | kEvRecovery | kEvSetup);
    resetInit();
    NVIC_EnableIRQ(USBSS_IRQn);
    NVIC_EnableIRQ(USBSS_LINK_IRQn);
    s_st = St::Up;
}

PA_COLD void clocksOn()
{
    RCC_HBPeriphClockCmd(RCC_HBPeriph_USBSS, ENABLE);
    RCC_PIPECmd(ENABLE);
    RCC_UTMIcmd(ENABLE);
}

/* EVT USBSS_Device_Init(DISABLE) without the delay: reset held CFG_USB_RESET_US, released from task(). */
PA_COLD void restartBegin()
{
    NVIC_DisableIRQ(USBSS_LINK_IRQn);
    NVIC_DisableIRQ(USBSS_IRQn);
    s_cfg = false;
    USBSSD->USB_CONTROL = USBSS_FORCE_RST;
    USBSSD->LINK_CFG |= LINK_PHY_RESET | U3_LINK_RESET;
    s_t0 = micros();
    s_st = St::ResetHold;
    s_restarts++;
    s_fails++;
    if (s_fails >= CFG_USB_LINK_FAILS && !s_linkFaulted) {
        s_linkFaulted = true;
        Fault::raise(FAULT_USB_LINK, (uint16_t)s_fails, faultRuntimeSeverity(FAULT_USB_LINK));
    }
}

PA_COLD void coldTask()
{
    const uint32_t ev = s_ev;
    if (s_st == St::ResetHold) {
        if (usSince(s_t0) >= CFG_USB_RESET_US) {
            USBSSD->USB_CONTROL &= ~USBSS_FORCE_RST;
            USBSSD->LINK_CFG &= ~(LINK_PHY_RESET | U3_LINK_RESET);
            linkInit();
        }
        return;
    }
    if (s_st != St::Up) {
        return;
    }
    if (ev & kEvSetup) {
        serveSetup();
    }
    if ((ev & kEvRecovery) && usSince(s_recovUs) >= CFG_USB_RECOVERY_US) {
        {
            Crit c;
            s_ev &= ~kEvRecovery;
        }
        phyWrite(0x12u, kPhyLowPwr);
    }
    if (ev & kEvRestart) {
        if (!s_restartDue) {
            s_restartDue = true;
            s_restartMs  = millis();
        } else if (msSince(s_restartMs) >= CFG_USB_RETRY_MS) {
            s_restartDue = false;
            {
                Crit c;
                s_ev &= ~kEvRestart;
            }
            restartBegin();
            return;
        }
    }
    if (s_cmdReady) {   /* command lines from the host */
        uint16_t n = s_cmdLen;
        if (n > CFG_USB_CMD_BYTES) {
            n = CFG_USB_CMD_BYTES;
        }
        s_cmdRx[n]  = 0u;
        char *line  = (char *)s_cmdRx;
        for (uint16_t i = 0u; i <= n; i++) {
            const char ch = (char)s_cmdRx[i];
            if (ch == '\n' || ch == '\r' || ch == '\0') {
                s_cmdRx[i] = 0u;
                if (*line) {
                    s_cmds++;
                    Console::exec(line);
                }
                line = (char *)&s_cmdRx[i + 1u];
            }
        }
        s_cmdReady = false;
        USBSSD->EP2_RX.UEP_RX_DMA            = (uint32_t)s_cmdRx;
        USBSSD->EP2_RX.UEP_RX_CHAIN_MAX_NUMP = 1u;   /* next command; ERDY goes out by itself */
    }
    if (s_cfg && !s_replyBusy && s_rlen[s_rq % CFG_USB_REPLY_BUFS] != 0u) {   /* console text to the host */
        Crit c;
        const uint32_t b = s_rq % CFG_USB_REPLY_BUFS;
        if (s_rq == s_wq) {   /* sending the one being filled: text goes on in the next */
            s_wq++;
            s_rlen[s_wq % CFG_USB_REPLY_BUFS] = 0u;
        }
        volatile USBSS_EP_TX_TypeDef &e = USBSSD->EP2_TX;
        s_replyBusy             = true;
        e.UEP_TX_DMA            = (uint32_t)s_reply[b];
        e.UEP_TX_DMA_OFS        = (uint16_t)CFG_USB_PKT;
        e.UEP_TX_CHAIN_LEN      = s_rlen[b];   /* under 1024: a short packet ends the host's read */
        e.UEP_TX_CHAIN_EXP_NUMP = 1u;
        s_replyBytes += s_rlen[b];
        s_rq++;
    }
}

/* Hal::dbgTee: every console byte while configured. Full buffer = dropped and counted, never waits. */
void tee(const char *s, size_t n)
{
    if (!s_cfg) {
        return;
    }
    while (n != 0u) {
        Crit     c;   /* a few bytes at a time, as DbgUart::write() */
        uint32_t b = s_wq % CFG_USB_REPLY_BUFS;
        if (s_rlen[b] >= CFG_USB_PKT - 1u) {   /* full: the next buffer, if the queue has one free */
            if (s_wq + 1u - s_rq + (s_replyBusy ? 1u : 0u) >= CFG_USB_REPLY_BUFS) {
                s_teeDrop += (uint32_t)n;
                return;
            }
            s_wq++;
            b         = s_wq % CFG_USB_REPLY_BUFS;
            s_rlen[b] = 0u;
        }
        const size_t room = CFG_USB_PKT - 1u - s_rlen[b];
        const size_t part = n < CFG_DBG_COPY_MAX ? n : CFG_DBG_COPY_MAX;
        const size_t take = part < room ? part : room;
        memcpy(&s_reply[b][s_rlen[b]], s, take);
        s_rlen[b] = (uint16_t)(s_rlen[b] + take);
        s += take;
        n -= take;
    }
}

/* ---------------------------------------------------------------- console */

PA_COLD_DATA const char kLinkName[][9] = {"U0", "U1", "U2", "U3", "disabled", "rx.det", "inactive", "polling",
                                          "recovery", "hot rst", "complnce", "loopback"};
PA_COLD_DATA const char kFmtLink[] = "  link %s, %s, addr %lu, %s\r\n";
PA_COLD_DATA const char kFmtStream[] = "  stream %lu frames %lu KB, %lu samples, lost %lu, late %lu, idle %lu\r\n";
PA_COLD_DATA const char kFmtCmd[] = "  cmd %lu, reply %lu B, dropped %lu\r\n";
PA_COLD_DATA const char kFmtErr[] = "  errors fifo %lu, setup %lu, ep %lu; restarts %lu, hot %lu, warm %lu, lmp %lu\r\n";
PA_COLD_DATA const char kSs[] = "SuperSpeed 5G";
PA_COLD_DATA const char kNoLink[] = "no link";
PA_COLD_DATA const char kCfgd[] = "configured";
PA_COLD_DATA const char kNotCfgd[] = "not configured";
PA_COLD_DATA const char kOff[] = "  usb off\r\n";
PA_COLD_DATA const char kFmtPll[] = "USBSS PLL not locked";
PA_COLD_DATA const char kFmtClk[] = "PLL %u, clock %u";
PA_COLD_DATA const char kFmtOk[] = "%s, %s, chip v%lu";

PA_COLD void cmdUsb(uint8_t, char **)
{
    if (s_st == St::Off || s_st == St::PllWait) {
        Debug::print(kOff);
        return;
    }
    const uint8_t l = s_link;
    const bool    u = l <= 3u && s_lmpOk != 0u;
    Debug::printf(kFmtLink, l < 12u ? kLinkName[l] : "?", u ? kSs : kNoLink,
                  (unsigned long)((USBSSD->USB_CONTROL >> 24) & 0x7Fu), s_cfg ? kCfgd : kNotCfgd);
    Debug::printf(kFmtStream, (unsigned long)s_frames, (unsigned long)(s_bytes >> 10), (unsigned long)s_samples,
                  (unsigned long)s_lostTotal, (unsigned long)s_bad, (unsigned long)s_idles);
    Debug::printf(kFmtCmd, (unsigned long)s_cmds, (unsigned long)s_replyBytes, (unsigned long)s_teeDrop);
    Debug::printf(kFmtErr, (unsigned long)s_fifoErr, (unsigned long)s_setupLost, (unsigned long)s_unknownEp,
                  (unsigned long)s_restarts, (unsigned long)s_hotRst, (unsigned long)s_warmRst, (unsigned long)s_lmpOk);
}

PA_COLD_DATA const char kName[] = "usb";
PA_COLD_DATA const char kHelp[] = "USB 3.0: link, speed, bytes, errors";

}  // namespace

namespace Usb {

PA_COLD Ladder::Status begin()
{
    s_chip = (DBGMCU_GetCHIPID() >> 4) & 0x0Fu;   /* EVT main.c */
    if (!(RCC->CTLR & RCC_USBSS_PLLON)) {
        RCC_USBSSPLLReferConfig(CFG_USB_PLL_REF_25M);   /* writable only with the PLL off (RM RCC PLLCFGR2) */
    }
    RCC->CTLR |= RCC_USBSS_PLLON;                      /* lock checked in verify(), never waited for here */
    s_st = St::PllWait;
    Hal::dbgTee(0u, tee);
    return Ladder::WAIT;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    if (s_st == St::PllWait) {
        if (!(RCC->CTLR & RCC_USBSS_PLLRDY)) {
            Fmt::format(detail, n, kFmtPll);
            return Ladder::WAIT;
        }
        clocksOn();
        linkInit();
    }
    if (!(RCC->CTLR & RCC_USBSS_PLLRDY) || !(RCC->HBPCENR & RCC_HBPeriph_USBSS)) {
        Fmt::format(detail, n, kFmtClk, (RCC->CTLR & RCC_USBSS_PLLRDY) != 0u,
                    (RCC->HBPCENR & RCC_HBPeriph_USBSS) != 0u);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, kFmtOk, kSs, s_cfg ? kCfgd : kNotCfgd, (unsigned long)s_chip);
    return Ladder::OK;
}

/* Every main-loop pass. The data path runs here in ITCM; flash code only when there is cold work. */
void task()
{
    const St st = s_st;
    if (st == St::Up && s_cfg) {
        streamTask();
    }
    if (st == St::ResetHold || (st == St::Up && (s_ev != 0u || s_cmdReady || (!s_replyBusy && s_rlen[s_rq % CFG_USB_REPLY_BUFS] != 0u)))) {
        coldTask();
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {kName, kHelp, cmdUsb},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Usb
