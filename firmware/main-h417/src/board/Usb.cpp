/*
 * board/Usb.cpp - S16: USB 3.0 SuperSpeed vendor device. Board notes in Usb.h.
 *
 * Sources: RM V1.7 chapter 27 (registers, cited by name); WCH EVT EXAM/USBSS/DEVICE/CH372Device V1.0.4
 * (ch32h417_usbss_device.c: init order, PHY register values, the link/LMP handler; ch32h417_usbss_it.c: EP0
 * flow and chain handling). USB 2.0 (USBHS, RM chapter 25): EVT EXAM/USBHS/DEVICE and our loader's endpoint 0. The same interfaces;
 * hsTick() goes over to it when the cable is in and SuperSpeed does not come up.
 *
 * Control transfers use SETUP flow control (USB_CONTROL SETUP_FLOW, RM 27.2.1.1): the device answers NRDY until
 * it sends ERDY, so the interrupt only latches the SETUP packet and the request is served from task(), in flash.
 */
#include "pa_irq.h"
#include "board/Usb.h"

#include <string.h>

#include "board/Acq.h"
#include "board/CapList.h"
#include "board/CapModel.h"
#include "board/CapTake.h"
#include "board/Logic.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/Spi2.h"
#include "board_config.h"
#include "board_faults.h"
#include "board_info.h"
#include "net/Net.h"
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

uint8_t s_ep0[CFG_USB_EP0_BYTES] __attribute__((aligned(64)));   /* a USB 2.0 packet stays inside 1 KB of memory */
uint8_t s_hdr[CFG_USB_HDR_BYTES] __attribute__((aligned(4)));
uint32_t s_logic[kLogicB / 4u];   /* of the frame in flight */
uint8_t s_cmdRx[CFG_USB_CMD_BYTES + 1u] __attribute__((aligned(4)));   /* +1: a terminator after a full packet */
uint8_t s_reply[CFG_USB_REPLY_BUFS][CFG_USB_PKT] __attribute__((aligned(4)));   /* each holds one short packet */

/* ---------------------------------------------------------------- network adapter: CDC-NCM, one Ethernet frame per block */

/* NTB16: a head of 12 bytes, the table of 16 with its one frame, the frame. Whole words, the USBSS DMA reads and writes them. */
constexpr uint32_t kNtbHead = 28u, kNtbTxB = kNtbHead + Net::kFrameMax + 6u, kNtbRxB = 2048u;   /* 2048: the least a PC takes (NCM 1.0, 6.2.1) */
constexpr uint32_t kNtbTxN  = 2u;
static_assert(kNtbTxB % 4u == 0u && kNtbRxB == 2u * CFG_USB_PKT, "words; two packets");
uint8_t s_ntbTx[kNtbTxN][kNtbTxB] __attribute__((aligned(4)));
uint8_t s_ntbRx[kNtbRxB] __attribute__((aligned(4)));
uint8_t s_note[16] __attribute__((aligned(4)));
bool              s_ncmUp;                       /* the PC opened the data interface */
volatile bool     s_ncmRx, s_noteBusy;
volatile uint16_t s_ncmRxN;
volatile uint32_t s_ncmSent;                     /* counted up by the interrupt, s_ncmPut by txSend */
uint32_t          s_ncmPut;
uint16_t          s_ncmSeq;
uint8_t           s_noteN;                       /* notes left: 2 the speed, 1 connected */
uint32_t          s_ncmIn, s_ncmOut, s_ncmBad;
uint32_t          s_badN, s_badHead;             /* the last bad block: bytes, its first word */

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

/* USB 2.0 */
struct HsTx {                      /* what an IN endpoint still has to send */
    uint32_t at[4];
    uint16_t left[4];
    uint8_t  i, n;
};
/* DAC writes and USB packets take turns, as with Ethernet (board/FrameTurn.h): data the USB block fetches in a write makes its third byte
 * late and moves the samples [V] 12-28. While a write waits or runs no packet is let go, and it waits for the one that is out. */
struct SsGo { uint32_t p; uint16_t last; uint8_t n; };
SsGo              s_sq[4][4];      /* SuperSpeed chains that wait for a write, by endpoint */
volatile uint8_t  s_sqN[4];
volatile uint8_t  s_held, s_out;   /* by endpoint: USB 2.0 packets that wait; let go and not seen to be taken */
uint32_t          s_goUs[4];
enum class E0 : uint8_t { Idle, In, StatusIn, Out };
volatile bool     s_hs, s_hsReset;
volatile bool     s_ssSeen;        /* a SuperSpeed port answered since the cable came in */
bool              s_wires;         /* the two wires are USB's, the debug port is off them */
uint8_t           s_noCable;       /* looks in a row without the cable: a plug bounces */
HsTx              s_tx[4];         /* endpoints 1 to 4 */
uint16_t          s_pkt = 512u;    /* 64 at 12 Mbit/s */
volatile uint16_t s_rxN;           /* bytes of the network block so far */
volatile E0       s_e0;
uint16_t          s_e0At, s_e0Left;
bool              s_e0Zero;        /* an empty packet ends the answer */
uint8_t           s_e0Tog;
/* what happened on USB 2.0, newest last: the console shows it after the cable is gone too */
enum Hap : uint8_t { HapCable = 1, HapOut, HapOn, HapOff, HapReset, HapSetup, HapStall, HapAddr, HapConf, HapState, HapSs };
struct HsLog {
    uint32_t ms, a;
};
HsLog             s_hsLog[40];     /* a: the kind in the top byte, 24 bits of it */
volatile uint32_t s_hsLogN, s_hsSetups;
uint32_t          s_ssAsked;       /* requests on USB 3.0, and how many came to their end: a PC that waits for one shows as a difference */
volatile uint32_t s_ssEnded;
bool              s_ssOpen;        /* the last one has not ended: ssAgain() */
uint8_t           s_ssTicks;
uint32_t          s_ssAt, s_ssResent;
/* `usb test`: at the next USB 2.0 cable the unit goes on and off the bus by itself, kTryN times each way it can start, and counts */
enum Way : uint8_t { WayOld = 0, WayEvt, WayQuiet, WayFull, WayN };   /* as 0.1.5; as WCH; that with the sampling at rest; that at 12 Mbit/s */
constexpr uint8_t kTryN = 6u;
struct HsTry {
    uint8_t  n, ok;
    uint16_t resets, setups, heard, deaf, over;   /* looks (10 ms) with the PC's 1 ms count going on, or standing; FIFO overflows */
};
HsTry             s_try[WayN];
uint8_t           s_way = WayEvt, s_test;     /* s_test: 0 none, 1 waits for a cable, 2 off the bus, 3 on it */
uint8_t           s_testI;                    /* round */
uint16_t          s_frame;
volatile uint32_t s_hsExtra;                  /* interrupts with nothing to do */
uint32_t          s_testMs, s_testCfgMs, s_testR0, s_testS0;
uint8_t           s_ask;           /* 'usb 2', 'usb 3': go over to that now, 0 no */
uint8_t           s_ssOff;         /* SuperSpeed while USB 2.0 runs: 1 held in reset, 2 its clocks and PLL off */
uint32_t          s_hsSeen;        /* last state in the log */
uint8_t           s_ssLog = 0xFFu; /* last SuperSpeed link state and low power bit in the log */
uint32_t          s_hsMs, s_hsTickMs, s_hsTog, s_hsResets, s_hsWait = CFG_USB_HS_WAIT_MS;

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
    USBSSD->UEP_TX_EN    = USBSS_EP1_TX_EN | USBSS_EP2_TX_EN | USBSS_EP3_TX_EN | USBSS_EP4_TX_EN;
    USBSSD->UEP_RX_EN    = USBSS_EP2_RX_EN | USBSS_EP4_RX_EN;
    USBSSD->UEP0_TX_CTRL = 0u;
    USBSSD->UEP0_RX_CTRL = 0u;
    USBSSD->UEP0_TX_DMA  = (uint32_t)s_ep0;
    USBSSD->UEP0_RX_DMA  = (uint32_t)s_ep0;
    USBSSD->EP1_TX.UEP_TX_CR = (uint8_t)CFG_USB_STREAM_BURST;   /* ERDY NUMP = the burst (RM 27.2.3.2) */
    USBSSD->EP2_TX.UEP_TX_CR = 1u;
    USBSSD->EP2_RX.UEP_RX_CR = 1u;
    USBSSD->EP3_TX.UEP_TX_CR = 1u;
    USBSSD->EP4_TX.UEP_TX_CR = 2u;
    USBSSD->EP4_RX.UEP_RX_CR = 2u;
    for (volatile uint8_t &n : s_sqN) {
        n = 0u;
    }
    s_out       = 0u;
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
        s_ssSeen         = s_ssSeen || s_link <= 3u || (s_link >= 7u && s_link <= 10u);   /* past looking: there is one */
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
        s_ssEnded          = s_ssEnded + 1u;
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
            } else if (ep == 3u) {
                USBSSD->EP3_TX.UEP_TX_CHAIN_ST |= USBSS_EP_TX_CHAIN_IF;
                s_noteBusy = false;
            } else if (ep == 4u) {
                USBSSD->EP4_TX.UEP_TX_CHAIN_ST |= USBSS_EP_TX_CHAIN_IF;
                s_ncmSent = s_ncmSent + 1u;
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
            } else if (ep == 4u) {
                const uint32_t n = USBSSD->EP4_RX.UEP_RX_CHAIN_NUMP, last = USBSSD->EP4_RX.UEP_RX_CHAIN_LEN & 0x7FFu;
                USBSSD->EP4_RX.UEP_RX_CHAIN_ST |= USBSS_EP_RX_CHAIN_IF;
                s_ncmRxN = (uint16_t)((n != 0u ? n - 1u : 0u) * CFG_USB_PKT + last);
                s_ncmRx  = true;
            } else {
                s_unknownEp++;
            }
        }
    }
}

/* ---- USB 2.0 */

/* V5F: what was written so far is out before what comes next. */
inline void hwOut()
{
#if defined(__riscv)
    __asm volatile("fence" : : : "memory");
#endif
}

void hap(Hap k, uint32_t a = 0u)
{
    const uint32_t n = s_hsLogN;
    s_hsLog[n % 40u] = {millis(), (uint32_t)k << 24 | (a & 0xFFFFFFu)};
    s_hsLogN         = n + 1u;
}

inline volatile uint32_t &hsTxDma(uint32_t ep) { return (&USBHSD->UEP1_TX_DMA)[ep - 1u]; }
inline volatile uint16_t &hsTxLen(uint32_t ep) { return *(volatile uint16_t *)((uintptr_t)&USBHSD->UEP0_TX_LEN + 4u * ep); }
inline volatile uint8_t  &hsTxCtl(uint32_t ep) { return *(volatile uint8_t *)((uintptr_t)&USBHSD->UEP0_TX_CTRL + 4u * ep); }

void letGo(uint32_t ep)
{
    s_goUs[ep - 1u] = micros();
    s_out           = (uint8_t)(s_out | 1u << ep);
}

/* The next packet. The control byte last: it clears DONE and lets the endpoint go. */
void hsTxGo(uint32_t ep)
{
    Crit c;
    if (Spi2::inSlot()) {
        s_held      = (uint8_t)(s_held | 1u << ep);
        hsTxCtl(ep) = USBHS_UEP_T_RES_NAK;   /* clears DONE too */
        return;
    }
    letGo(ep);
    const HsTx &t = s_tx[ep - 1u];
    hsTxDma(ep) = t.at[t.i];
    hsTxLen(ep) = t.left[t.i] < s_pkt ? t.left[t.i] : s_pkt;
    hwOut();
    hsTxCtl(ep) = USBHS_UEP_T_RES_ACK;
}

/* Interrupts off. n = 0: an empty packet. */
void hsTxAdd(uint32_t ep, const void *p, uint32_t n)
{
    HsTx          &t = s_tx[ep - 1u];
    const uint32_t k = (t.i + t.n) & 3u;
    t.at[k]   = (uint32_t)p;
    t.left[k] = (uint16_t)n;
    if (t.n++ == 0u) {
        hsTxGo(ep);
    }
}

void hsE0Go()
{
    USBHSD->UEP0_DMA     = (uint32_t)&s_ep0[s_e0At];
    USBHSD->UEP0_TX_LEN  = s_e0Left < 64u ? s_e0Left : 64u;
    hwOut();
    USBHSD->UEP0_TX_CTRL = (uint8_t)(s_e0Tog | USBHS_UEP_T_RES_ACK);
}

void hsSent(uint32_t ep)
{
    if (ep == 0u) {
        if (s_e0 == E0::In) {
            const uint16_t k = USBHSD->UEP0_TX_LEN;
            if (k == 64u && (s_e0Left > 64u || s_e0Zero)) {
                s_e0At   = (uint16_t)(s_e0At + k);
                s_e0Left = (uint16_t)(s_e0Left - k);
                s_e0Tog ^= USBHS_UEP_T_TOG_DATA1;
                hsE0Go();
                return;
            }
        } else if (s_addrPend) {
            USBHSD->DEV_AD = s_addrPend;
            hap(HapAddr, s_addrPend);
            s_addrPend     = 0u;
        }
        s_e0 = E0::Idle;
        USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;   /* clears DONE. The receive side is open since hsGot(): written here, a SETUP that
                                                       * had just come was lost */
        return;
    }
    if (ep > 4u) {
        s_unknownEp++;
        return;
    }
    HsTx          &t = s_tx[ep - 1u];
    const uint16_t k = hsTxLen(ep);
    {
        Crit c;
        s_out = (uint8_t)(s_out & ~(1u << ep));
    }
    if (t.n == 0u) {
        hsTxCtl(ep) = USBHS_UEP_T_RES_NAK;
        return;
    }
    t.at[t.i] += k;
    t.left[t.i] = (uint16_t)(t.left[t.i] - k);
    if (t.left[t.i] == 0u) {
        t.i = (uint8_t)((t.i + 1u) & 3u);
        t.n--;
        if (ep == 4u) {
            s_ncmSent = s_ncmSent + 1u;
        }
    }
    if (t.n != 0u) {
        hsTxGo(ep);
        return;
    }
    hsTxCtl(ep) = USBHS_UEP_T_RES_NAK;
    if (ep == 1u) {
        s_ifUs = micros();
    } else if (ep == 2u) {
        s_replyBusy = false;
    } else if (ep == 3u) {
        s_noteBusy = false;
    }
}

void hsGot(uint32_t ep)
{
    if (ep == 0u) {
        uint8_t next = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
        if (USBHSD->UEP0_RX_CTRL & USBHS_UEP_R_SETUP_IS) {
            const volatile uint32_t *w = (const volatile uint32_t *)&s_ep0[s_e0At];
            if (!(w[0] & 0x80u) && w[1] >> 16) {
                next = USBHS_UEP_R_RES_NAK;   /* data follows: not before hsAnswer() has looked */
            }
            s_setup[0]           = w[0];
            s_setup[1]           = w[1];
            s_e0                 = E0::Idle;
            s_ev                 = s_ev | kEvSetup;
            s_hsSetups           = s_hsSetups + 1u;
            if (!s_cfg) {
                hap(HapSetup, w[0] >> 8);   /* value, request */
            }
            USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        } else if (s_e0 == E0::Out) {
            s_e0                 = E0::StatusIn;
            USBHSD->UEP0_TX_LEN  = 0u;
            USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_ACK;
        }
        USBHSD->UEP0_RX_CTRL = next;
    } else if (ep == 2u) {
        s_cmdLen             = USBHSD->UEP2_RX_LEN;
        USBHSD->UEP2_RX_CTRL = USBHS_UEP_R_RES_NAK;   /* until task() has read it: the PC waits */
        s_cmdReady           = true;
    } else if (ep == 4u) {
        const uint16_t n = USBHSD->UEP4_RX_LEN;
        s_hsTog += (USBHSD->UEP4_RX_CTRL & USBHS_UEP_R_TOG_MATCH) ? 0u : 1u;
        s_rxN = (uint16_t)(s_rxN + n);
        if (n < s_pkt || s_rxN >= kNtbRxB) {
            USBHSD->UEP4_RX_CTRL = USBHS_UEP_R_RES_NAK;
            s_ncmRxN             = s_rxN;
            s_ncmRx              = true;
        } else {
            USBHSD->UEP4_RX_DMA  = (uint32_t)&s_ntbRx[s_rxN];
            USBHSD->UEP4_RX_CTRL = USBHS_UEP_R_RES_ACK;
        }
    } else {
        s_unknownEp++;
    }
}

PA_HOT void hsEpInit();

void hsIsr()
{
    const uint8_t fg = USBHSD->INT_FG;
    if (fg & USBHS_UDIF_BUS_RST) {
        USBHSD->DEV_AD = 0u;
        hap(HapReset);
        s_cfg          = false;
        s_hsReset      = true;   /* the endpoints from task(): the PC leaves 10 ms */
        s_ev           = s_ev & ~kEvSetup;
        if (s_way != WayOld) {
            hsEpInit();   /* at once, as WCH does it: up to 10 ms later it could meet the PC's first packet */
        }
        USBHSD->INT_FG = USBHS_UDIF_BUS_RST;
    } else if (fg & USBHS_UDIF_RTX_ACT) {
        /* Each endpoint's own DONE: INT_ST names the last one only, and one that ended with it was lost for good: the network's
         * receive side stood still after 3 frames [V] 12-28 */
        bool none = true;
        for (uint32_t ep = 0u; ep <= 4u; ep++) {
            if (hsTxCtl(ep) & USBHS_UEP_T_DONE) {
                hsSent(ep);
                none = false;
            }
        }
        if (USBHSD->UEP0_RX_CTRL & USBHS_UEP_R_DONE) {
            hsGot(0u);
            none = false;
        }
        if (USBHSD->UEP2_RX_CTRL & USBHS_UEP_R_DONE) {
            hsGot(2u);
            none = false;
        }
        if (USBHSD->UEP4_RX_CTRL & USBHS_UEP_R_DONE) {
            hsGot(4u);
            none = false;
        }
        if (none) {   /* the flag of a transfer dealt with already. INT_ST still names it: taken again, a piece never sent counted as sent
                       * and 3.5 % of the network's packets were gone [V] 12-28 */
            s_hsExtra = s_hsExtra + 1u;
        }
    } else {
        USBHSD->INT_FG = fg;
    }
    hwOut();
    (void)USBHSD->INT_FG;   /* read back: the writes above are there before the interrupt ends, or it comes once more */
}

/* SuperSpeed: n packets from p, the last one 'last' bytes. The registers stand 32 bytes apart (RM 27.2.3). */
volatile USBSS_EP_TX_TypeDef &ssTx(uint32_t ep) { return *(volatile USBSS_EP_TX_TypeDef *)((uintptr_t)&USBSSD->EP1_TX + 32u * (ep - 1u)); }
void ssGo(uint32_t ep, const SsGo &g)
{
    volatile USBSS_EP_TX_TypeDef &e = ssTx(ep);
    letGo(ep);
    e.UEP_TX_DMA            = g.p;
    e.UEP_TX_DMA_OFS        = (uint16_t)CFG_USB_PKT;
    e.UEP_TX_CHAIN_LEN      = g.last;
    e.UEP_TX_CHAIN_EXP_NUMP = g.n;   /* enables the chain */
}
void ssSend(uint32_t ep, const void *p, uint32_t n, uint32_t last)
{
    Crit c;
    const SsGo g = {(uint32_t)p, (uint16_t)last, (uint8_t)n};
    const uint32_t k = s_sqN[ep - 1u];
    if (k == 0u && !Spi2::inSlot()) {
        ssGo(ep, g);
    } else if (k < 4u) {   /* no more chains than that are given to an endpoint at a time */
        s_sq[ep - 1u][k] = g;
        s_sqN[ep - 1u]   = (uint8_t)(k + 1u);
    }
}

/* Arm one chain on EP1 IN: n packets from p, the last one 'last' bytes (RM 27.2.3.7-27.2.3.11). */
inline void chain(const void *p, uint8_t n, uint16_t last)
{
    if (s_hs) {
        hsTxAdd(1u, p, (n - 1u) * CFG_USB_PKT + last);
        return;
    }
    ssSend(1u, p, n, last);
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
#if CFG_DEV_CORR
    if (count != 0u) {   /* behind the ends, as in a packed network frame: moves. What the unit takes off is there already */
        const uint32_t moves = Setpoints::startIn(first) | (uint32_t)(Relay::streamWord(first) | StreamCorr::kRiseTimed) << 16;
        memcpy(s_hdr + sizeof(h), &moves, sizeof(moves));
    }
#endif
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

/* ---- network adapter */

inline uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
inline void     put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

void ncmArm()
{
    if (s_hs) {
        Crit c;
        s_rxN                = 0u;
        USBHSD->UEP4_RX_DMA  = (uint32_t)s_ntbRx;
        USBHSD->UEP4_RX_CTRL = USBHS_UEP_R_RES_ACK;
        return;
    }
    USBSSD->EP4_RX.UEP_RX_DMA            = (uint32_t)s_ntbRx;
    USBSSD->EP4_RX.UEP_RX_DMA_OFS        = (uint16_t)CFG_USB_PKT;
    USBSSD->EP4_RX.UEP_RX_CHAIN_MAX_NUMP = 2u;
}

uint8_t *ncmTxBuf() { return !s_ncmUp || s_ncmPut - s_ncmSent >= kNtbTxN ? nullptr : &s_ntbTx[s_ncmPut % kNtbTxN][kNtbHead]; }

void ncmTxSend(uint16_t n)
{
    uint8_t *const b     = s_ntbTx[s_ncmPut % kNtbTxN];
    uint32_t       total = kNtbHead + n;
    total += total % 64u == 0u ? 4u : 0u;   /* a short packet ends the block, at every speed */
    memcpy(b, "NCMH", 4);
    put16(b + 4, 12u);
    put16(b + 6, s_ncmSeq++);
    put16(b + 8, total);
    put16(b + 10, 12u);
    memcpy(b + 12, "NCM0", 4);
    put16(b + 16, 16u);
    put16(b + 18, 0u);
    put16(b + 20, kNtbHead);
    put16(b + 22, n);
    memset(b + 24, 0, 4);
    const uint32_t k = (total + CFG_USB_PKT - 1u) / CFG_USB_PKT;
    s_ncmPut++;
    s_ncmOut++;
    Crit c;
    if (s_hs) {
        hsTxAdd(4u, b, total);
        return;
    }
    ssSend(4u, b, k, total - (k - 1u) * CFG_USB_PKT);
}

/* One block from the PC: its frames go to the network code. */
void ncmTake(uint32_t n)
{
    const uint8_t *b = s_ntbRx;
    if (n < kNtbHead || n > kNtbRxB || memcmp(b, "NCMH", 4) != 0) {
        s_ncmBad++;
        s_badN = n;
        memcpy(&s_badHead, b, 4);
        return;
    }
    uint32_t at = le16(b + 10);
    for (uint32_t tables = 0u; at != 0u && tables < 4u; tables++) {
        if (at + 16u > n || memcmp(b + at, "NCM0", 4) != 0) {
            s_ncmBad++;
            return;
        }
        const uint32_t end = at + le16(b + at + 4u);
        for (uint32_t e = at + 8u; e + 4u <= end && e + 4u <= n; e += 4u) {
            const uint32_t o = le16(b + e), k = le16(b + e + 2u);
            if (o == 0u || k == 0u) {
                break;
            }
            if (o + k > n || k > Net::kFrameMax) {
                s_ncmBad++;
                break;
            }
            s_ncmIn++;
            Net::input(b + o, (uint16_t)k, 1u);
        }
        at = le16(b + at + 6u);
    }
}

/* The data path, every task() pass while configured. */
void streamTask()
{
    if (s_inflight) {
        if (s_hs ? *(volatile uint8_t *)&s_tx[0].n != 0u
                 : s_sqN[0] != 0u || (USBSSD->EP1_TX.UEP_TX_ST & (USBSS_EP_TX_INT_FLAG | USBSS_EP_TX_CHAIN_EN_MASK)) != 0u) {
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
#if CFG_DEV_CORR
    static_assert(sizeof(Usb::Hdr) + 4u + CapList::kMost <= CFG_USB_HDR_BYTES, "the list fits the header packet");
    const int32_t listed = CapTake::list(s_cur, v.done, s_hdr + sizeof(Usb::Hdr) + 4u);
    if (listed < 0) {
        return;   /* it needs the frame behind this one */
    }
    if (listed == 0) {
        s_hdr[sizeof(Usb::Hdr) + 4u] = 0u;   /* none */
    }
#endif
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
extern "C" void USBHS_IRQHandler(void) PA_IRQ;
extern "C" void USBHS_IRQHandler(void) { hsIsr(); }

/* ================================================================ cold: flash (PA_COLD) */

namespace {

/* ---------------------------------------------------------------- descriptors */

enum : uint8_t { kStrLang, kStrManu, kStrProd, kStrSerial, kStrMac, kStrNet, kStrCount };

PA_COLD_DATA const uint8_t kDevDesc[18] = {
    18, 0x01, 0x00, 0x03,   /* USB 3.0 */
    0xEF, 0x02, 0x01,       /* functions of several interfaces (IAD) */
    9,                      /* EP0 512 B (2^9), SuperSpeed */
    (uint8_t)CFG_USB_VID, (uint8_t)(CFG_USB_VID >> 8), (uint8_t)CFG_USB_PID, (uint8_t)(CFG_USB_PID >> 8),
    (uint8_t)CFG_USB_BCD_DEVICE, (uint8_t)(CFG_USB_BCD_DEVICE >> 8),
    kStrManu, kStrProd, kStrSerial, 1,
};

#define PA_EP(addr, burst) 7, 0x05, (addr), 0x02, 0x00, 0x04, 0x00, /* bulk 1024 B */ \
                           6, 0x30, (uint8_t)((burst) - 1u), 0x00, 0x00, 0x00   /* SS companion */
PA_COLD_DATA const uint8_t kCfgDesc[] = {
    9, 0x02, 160, 0, 3, 1, 0, 0xC0, 0,   /* three interfaces, self-powered (24 V), 0 mA from VBUS */
    9, 0x04, 0, 0, 3, 0xFF, 0x00, 0x00, 0,   /* interface 0, vendor: samples and console */
    PA_EP(0x81u, CFG_USB_STREAM_BURST),
    PA_EP(0x02u, 1u),
    PA_EP(0x82u, 1u),
    8, 0x0B, 1, 2, 0x02, 0x0D, 0x00, kStrNet,   /* interfaces 1 and 2: the network adapter, CDC-NCM 1.0 */
    9, 0x04, 1, 0, 1, 0x02, 0x0D, 0x00, kStrNet,
    5, 0x24, 0x00, 0x10, 0x01,               /* CDC 1.10 */
    5, 0x24, 0x06, 1, 2,                     /* interface 2 carries the data of 1 */
    13, 0x24, 0x0F, kStrMac, 0, 0, 0, 0, (uint8_t)Net::kFrameMax, (uint8_t)(Net::kFrameMax >> 8), 0, 0, 0,
    6, 0x24, 0x1A, 0x00, 0x01, 0x01,         /* NCM 1.00, takes a packet filter */
    7, 0x05, 0x83, 0x03, 16, 0, 8, 6, 0x30, 0, 0, 16, 0,   /* notes to the PC: interrupt, 16 bytes */
    9, 0x04, 2, 0, 0, 0x0A, 0x00, 0x01, 0,   /* closed */
    9, 0x04, 2, 1, 2, 0x0A, 0x00, 0x01, 0,   /* open */
    PA_EP(0x84u, 2u),
    PA_EP(0x04u, 2u),
};
static_assert(sizeof(kCfgDesc) == 160u, "wTotalLength");

/* MS OS 2.0 descriptor set: interface 0 is WinUSB, DeviceInterfaceGUIDs {AB3690B1-0C69-47DB-BB59-E79C17B6E569}; 1 and 2 are the
 * network adapter (Windows 10 knows it by this name, Windows 11 by its class). */
PA_COLD_DATA const uint8_t kMsOs20[] = {
    10, 0, 0x00, 0x00, 0x00, 0x00, 0x03, 0x06, 206, 0,   /* Windows 8.1 on, 206 bytes in all */
    8, 0, 0x01, 0x00, 0, 0, 196, 0,                       /* configuration 1 */
    8, 0, 0x02, 0x00, 0, 0, 160, 0,                       /* the function at interface 0 */
    20, 0, 0x03, 0x00, 'W', 'I', 'N', 'U', 'S', 'B', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x84, 0x00, 0x04, 0x00, 0x07, 0x00, 0x2A, 0x00, 0x44, 0x00, 0x65, 0x00, 0x76, 0x00, 0x69, 0x00,
    0x63, 0x00, 0x65, 0x00, 0x49, 0x00, 0x6E, 0x00, 0x74, 0x00, 0x65, 0x00, 0x72, 0x00, 0x66, 0x00,
    0x61, 0x00, 0x63, 0x00, 0x65, 0x00, 0x47, 0x00, 0x55, 0x00, 0x49, 0x00, 0x44, 0x00, 0x73, 0x00,
    0x00, 0x00, 0x50, 0x00, 0x7B, 0x00, 0x41, 0x00, 0x42, 0x00, 0x33, 0x00, 0x36, 0x00, 0x39, 0x00,
    0x30, 0x00, 0x42, 0x00, 0x31, 0x00, 0x2D, 0x00, 0x30, 0x00, 0x43, 0x00, 0x36, 0x00, 0x39, 0x00,
    0x2D, 0x00, 0x34, 0x00, 0x37, 0x00, 0x44, 0x00, 0x42, 0x00, 0x2D, 0x00, 0x42, 0x00, 0x42, 0x00,
    0x35, 0x00, 0x39, 0x00, 0x2D, 0x00, 0x45, 0x00, 0x37, 0x00, 0x39, 0x00, 0x43, 0x00, 0x31, 0x00,
    0x37, 0x00, 0x42, 0x00, 0x36, 0x00, 0x45, 0x00, 0x35, 0x00, 0x36, 0x00, 0x39, 0x00, 0x7D, 0x00,
    0x00, 0x00, 0x00, 0x00,
    8, 0, 0x02, 0x00, 1, 0, 28, 0,                        /* the function at interface 1 */
    20, 0, 0x03, 0x00, 'W', 'I', 'N', 'N', 'C', 'M', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
static_assert(sizeof(kMsOs20) == 206u, "wTotalLength");

/* BOS: USB 2.0 extension, SuperSpeed capability (12 M, 480 M and 5 G, everything works from 480 M on), MS OS 2.0 platform capability. */
PA_COLD_DATA const uint8_t kBos[] = {
    5, 0x0F, 50, 0, 3,
    7, 0x10, 0x02, 0x00, 0x00, 0x00, 0x00,
    10, 0x10, 0x03, 0x00, 0x0E, 0x00, 0x02, 0x0A, 0xFF, 0x07,
    28, 0x10, 0x05, 0x00,
    0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C, 0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F,   /* MS OS 2.0 UUID */
    0x00, 0x00, 0x03, 0x06,   /* Windows 8.1 on */
    (uint8_t)sizeof(kMsOs20), 0, (uint8_t)CFG_USB_MS_VENDOR, 0,
};
static_assert(sizeof(kBos) == 50u, "BOS wTotalLength");

PA_COLD_DATA const char kManu[] = "PowerAnalyzer";   /* OWNER: set the maker's name */
PA_COLD_DATA const char kProd[] = BOARD_PRODUCT;
PA_COLD_DATA const char kFmtSer[] = "%08lX%08lX%08lX";
PA_COLD_DATA const char kFmtMac[] = "%02X%02X%02X%02X%02X%02X";
PA_COLD_DATA const char kNetName[] = BOARD_PRODUCT " network";

/* ---------------------------------------------------------------- standard requests (USB 3.2 chapter 9) */

enum : uint8_t {
    kGetStatus = 0, kClearFeature = 1, kSetFeature = 3, kSetAddress = 5, kGetDescriptor = 6, kGetConfiguration = 8,
    kSetConfiguration = 9, kGetInterface = 10, kSetInterface = 11, kSetSel = 48, kSetIsochDelay = 49,
};
enum : uint8_t { kDescDevice = 1, kDescConfig = 2, kDescString = 3, kDescQual = 6, kDescOther = 7, kDescBos = 15 };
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
        } else if (idx == kStrMac) {
            uint8_t m[6];
            Net::usbPcMac(m);
            Fmt::format(ser, sizeof(ser), kFmtMac, m[0], m[1], m[2], m[3], m[4], m[5]);
            s = ser;
        } else if (idx == kStrNet) {
            s = kNetName;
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

/* The configuration for USB 2.0: the one above without its SuperSpeed parts, bulk packets of pkt bytes. */
PA_COLD uint16_t hsCfgDesc(uint8_t type, uint16_t pkt)
{
    uint16_t n = 0u;
    for (uint16_t at = 0u; at < sizeof(kCfgDesc); at = (uint16_t)(at + kCfgDesc[at])) {
        const uint8_t *d = &kCfgDesc[at];
        if (d[1] == 0x30u) {
            continue;
        }
        memcpy(&s_ep0[n], d, d[0]);
        if (d[1] == 0x05u && d[3] == 0x02u) {
            put16(&s_ep0[n + 4u], pkt);
        }
        n = (uint16_t)(n + d[0]);
    }
    s_ep0[1] = type;
    put16(&s_ep0[2], n);
    return n;
}

/* Data 0 next, nothing to send. The bit follows by itself: it is set only while that is off (RM 25.2.1.34). */
PA_COLD void hsEpClear(uint8_t addr)
{
    const uint32_t ep  = addr & 0x7Fu;
    const uint16_t bit = (uint16_t)(1u << ep);
    if (ep == 0u || ep > 4u) {
        return;
    }
    Crit c;
    if (addr & 0x80u) {
        s_tx[ep - 1u] = {};
        s_held        = (uint8_t)(s_held & ~(1u << ep));
        s_out         = (uint8_t)(s_out & ~(1u << ep));
        USBHSD->UEP_TX_TOG_AUTO = (uint16_t)(USBHSD->UEP_TX_TOG_AUTO & ~bit);
        hsTxCtl(ep)             = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
        USBHSD->UEP_TX_TOG_AUTO = (uint16_t)(USBHSD->UEP_TX_TOG_AUTO | bit);
        if (ep == 1u) {
            s_inflight = false;
        } else if (ep == 2u) {
            s_replyBusy = false;
        } else if (ep == 3u) {
            s_noteBusy = false;
        } else {
            s_ncmSent = s_ncmPut;
        }
        return;
    }
    if (ep != 2u && ep != 4u) {
        return;
    }
    volatile uint8_t &ctl = ep == 2u ? USBHSD->UEP2_RX_CTRL : USBHSD->UEP4_RX_CTRL;
    USBHSD->UEP_RX_TOG_AUTO = (uint16_t)(USBHSD->UEP_RX_TOG_AUTO & ~bit);
    ctl                     = USBHS_UEP_R_TOG_DATA0 | USBHS_UEP_R_RES_NAK;
    USBHSD->UEP_RX_TOG_AUTO = (uint16_t)(USBHSD->UEP_RX_TOG_AUTO | bit);
    if (ep == 2u) {
        s_cmdReady = false;
        ctl        = USBHS_UEP_R_RES_ACK;
    } else {
        s_ncmRx = false;
        if (s_ncmUp) {
            ncmArm();
        }
    }
}

/* Every endpoint as after a reset (EVT USBHS_Device_Endp_Init). */
PA_HOT void hsEpInit()
{
    USBHSD->UEP_TX_EN       = USBHS_UEP0_T_EN | USBHS_UEP1_T_EN | USBHS_UEP2_T_EN | USBHS_UEP3_T_EN | USBHS_UEP4_T_EN;
    USBHSD->UEP_RX_EN       = USBHS_UEP0_R_EN | USBHS_UEP2_R_EN | USBHS_UEP4_R_EN;
    USBHSD->UEP_TX_TOG_AUTO = USBHS_UEP1_T_EN | USBHS_UEP2_T_EN | USBHS_UEP3_T_EN | USBHS_UEP4_T_EN;
    USBHSD->UEP_RX_TOG_AUTO = USBHS_UEP2_R_EN | USBHS_UEP4_R_EN;
    USBHSD->UEP0_MAX_LEN    = 64u;
    USBHSD->UEP1_MAX_LEN    = s_pkt;
    USBHSD->UEP2_MAX_LEN    = s_pkt;
    USBHSD->UEP3_MAX_LEN    = 16u;
    USBHSD->UEP4_MAX_LEN    = s_pkt;
    USBHSD->UEP2_RX_DMA     = (uint32_t)s_cmdRx;
    USBHSD->UEP4_RX_DMA     = (uint32_t)s_ntbRx;
    s_held = s_out = 0u;
    for (uint32_t ep = 1u; ep <= 4u; ep++) {
        s_tx[ep - 1u] = {};
        hsTxCtl(ep)   = USBHS_UEP_T_RES_NAK;
    }
    USBHSD->UEP2_RX_CTRL = USBHS_UEP_R_RES_NAK;
    USBHSD->UEP4_RX_CTRL = USBHS_UEP_R_RES_NAK;
    s_cfg = s_inflight = s_replyBusy = s_cmdReady = s_noteBusy = s_ncmRx = false;
    s_addrPend = 0u;
    s_e0       = E0::Idle;
    s_e0At     = 0u;
    USBHSD->UEP0_DMA     = (uint32_t)s_ep0;
    USBHSD->UEP0_TX_LEN  = 0u;
    USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
    USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_RES_ACK;
    hwOut();
}

/* The answer to one SETUP. */
PA_COLD void hsAnswer(bool ok, bool in, uint16_t len, uint16_t wlen)
{
    Crit c;
    if (s_ev & kEvSetup) {
        return;   /* the PC gave up on this one and asked again */
    }
    s_e0At           = 0u;
    USBHSD->UEP0_DMA = (uint32_t)s_ep0;
    if (!ok) {
        s_addrPend           = 0u;
        hap(HapStall);
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_STALL;
        USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_STALL;
    } else if (in) {
        s_e0     = E0::In;
        s_e0Left = len < wlen ? len : wlen;
        s_e0Zero = len < wlen;
        s_e0Tog  = USBHS_UEP_T_TOG_DATA1;
        hsE0Go();
    } else if (wlen == 0u) {
        s_e0                 = E0::StatusIn;
        USBHSD->UEP0_TX_LEN  = 0u;
        USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_ACK;
    } else {
        s_e0                 = E0::Out;
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
    }
}

/* Clear a halt (or reset an endpoint after SET_CONFIGURATION): EVT USBSS_Endp_Clear_Feature. */
PA_COLD void epClear(uint8_t addr)
{
    if (s_hs) {
        hsEpClear(addr);
        return;
    }
    /* Read back: the clear bits go to 0 by themselves, and values written before that are cleared too. The first command after plugging
     * in was lost that way [V] 26.1300 */
    const auto tx = [](volatile USBSS_EP_TX_TypeDef &e, uint8_t burst) {
        e.UEP_TX_CR = (uint8_t)(USBSS_EP_TX_CLR | USBSS_EP_TX_CHAIN_CLR | burst);
        (void)e.UEP_TX_CR;
        e.UEP_TX_CR = burst;
    };
    const auto rx = [](volatile USBSS_EP_RX_TypeDef &e, uint8_t burst) {
        e.UEP_RX_CR = (uint8_t)(USBSS_EP_RX_CLR | USBSS_EP_RX_CHAIN_CLR | burst);
        (void)e.UEP_RX_CR;
        e.UEP_RX_CR = burst;
    };
    if (addr >= 0x81u && addr <= 0x84u) {   /* chains that wait for a DAC write go with it */
        Crit c;
        s_sqN[addr - 0x81u] = 0u;
    }
    switch (addr) {
    case 0x81u:
        tx(USBSSD->EP1_TX, (uint8_t)CFG_USB_STREAM_BURST);
        s_inflight = false;
        break;
    case 0x82u:
        tx(USBSSD->EP2_TX, 1u);
        s_replyBusy = false;
        break;
    case 0x02u:
        rx(USBSSD->EP2_RX, 1u);
        s_cmdReady = false;
        USBSSD->EP2_RX.UEP_RX_DMA            = (uint32_t)s_cmdRx;
        USBSSD->EP2_RX.UEP_RX_CHAIN_MAX_NUMP = 1u;
        break;
    case 0x83u:
        tx(USBSSD->EP3_TX, 1u);
        s_noteBusy = false;
        break;
    case 0x84u:
        tx(USBSSD->EP4_TX, 2u);
        s_ncmSent = s_ncmPut;
        break;
    case 0x04u:
        rx(USBSSD->EP4_RX, 2u);
        s_ncmRx = false;
        if (s_ncmUp) {
            ncmArm();
        }
        break;
    default:
        break;
    }
}

/* The PC opened (1) or closed (0) the adapter's data interface. */
PA_COLD void ncmSet(bool on)
{
    s_ncmUp = on;
    epClear(0x84u);
    epClear(0x04u);
    s_noteN = on ? 2u : 0u;
    if (on) {
        Net::usbDriver({ncmTxBuf, ncmTxSend, nullptr, nullptr, false});
    }
    Net::usb(on, s_hs ? 1u : 2u);
}

/* CDC: the line's speed, then "connected". Without them Windows shows the cable as unplugged. */
PA_COLD void ncmNote()
{
    static PA_COLD_DATA const uint8_t kSpeed[16] = {0xA1, 0x2A, 0, 0, 1, 0, 8, 0, 0x00, 0xCA, 0x9A, 0x3B, 0x00, 0xCA, 0x9A, 0x3B};   /* 1 Gbit/s */
    static PA_COLD_DATA const uint8_t kOn[8]     = {0xA1, 0x00, 1, 0, 1, 0, 0, 0};
    const uint16_t n = s_noteN == 2u ? 16u : 8u;
    memcpy(s_note, s_noteN == 2u ? kSpeed : kOn, n);
    if (s_hs && n == 16u) {
        const uint32_t bps = s_pkt == 512u ? 480000000u : 12000000u;
        memcpy(s_note + 8, &bps, 4);
        memcpy(s_note + 12, &bps, 4);
    }
    s_noteN--;
    s_noteBusy = true;
    if (s_hs) {
        Crit c;
        hsTxAdd(3u, s_note, n);
        return;
    }
    ssSend(3u, s_note, 1u, n);
}

PA_COLD bool epHalted(uint8_t addr)
{
    if (s_hs) {
        const uint32_t ep = addr & 0x7Fu;
        return ep >= 1u && ep <= 4u && (addr & 0x80u) && (hsTxCtl(ep) & USBHS_UEP_T_RES_MASK) == USBHS_UEP_T_RES_STALL;
    }
    if (addr == 0x81u) return (USBSSD->EP1_TX.UEP_TX_CR & USBSS_EP_TX_HALT) != 0u;
    if (addr == 0x82u) return (USBSSD->EP2_TX.UEP_TX_CR & USBSS_EP_TX_HALT) != 0u;
    if (addr == 0x02u) return (USBSSD->EP2_RX.UEP_RX_CR & USBSS_EP_RX_HALT) != 0u;
    if (addr == 0x83u) return (USBSSD->EP3_TX.UEP_TX_CR & USBSS_EP_TX_HALT) != 0u;
    if (addr == 0x84u) return (USBSSD->EP4_TX.UEP_TX_CR & USBSS_EP_TX_HALT) != 0u;
    if (addr == 0x04u) return (USBSSD->EP4_RX.UEP_RX_CR & USBSS_EP_RX_HALT) != 0u;
    return false;
}

PA_COLD bool epHalt(uint8_t addr)
{
    if (s_hs) {
        const uint32_t ep = addr & 0x7Fu;
        if (ep > 4u || (!(addr & 0x80u) && ep != 0u && ep != 2u && ep != 4u)) {
            return false;
        }
        if (ep != 0u && (addr & 0x80u)) {
            hsTxCtl(ep) = USBHS_UEP_T_RES_STALL;
        } else if (ep == 2u) {
            USBHSD->UEP2_RX_CTRL = USBHS_UEP_R_RES_STALL;
        } else if (ep == 4u) {
            USBHSD->UEP4_RX_CTRL = USBHS_UEP_R_RES_STALL;
        }
        return true;
    }
    if (addr == 0x81u) {
        USBSSD->EP1_TX.UEP_TX_CR |= USBSS_EP_TX_HALT;
    } else if (addr == 0x82u) {
        USBSSD->EP2_TX.UEP_TX_CR |= USBSS_EP_TX_HALT;
    } else if (addr == 0x02u) {
        USBSSD->EP2_RX.UEP_RX_CR |= USBSS_EP_RX_HALT;
    } else if (addr == 0x83u) {
        USBSSD->EP3_TX.UEP_TX_CR |= USBSS_EP_TX_HALT;
    } else if (addr == 0x84u) {
        USBSSD->EP4_TX.UEP_TX_CR |= USBSS_EP_TX_HALT;
    } else if (addr == 0x04u) {
        USBSSD->EP4_RX.UEP_RX_CR |= USBSS_EP_RX_HALT;
    } else {
        return addr == 0x00u;
    }
    return true;
}

PA_COLD void configured(bool on)
{
    if (s_hs) {
        USBHSD->UEP1_MAX_LEN = s_pkt;
        USBHSD->UEP2_MAX_LEN = s_pkt;
        USBHSD->UEP4_MAX_LEN = s_pkt;
        hap(HapConf, on);
    }
    ncmSet(false);
    epClear(0x83u);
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
    if (s_hs) {
        s_pkt = (USBHSD->MIS_ST & USBHS_UDMS_HS_MOD) ? 512u : 64u;
    } else {
        s_ssAsked++;
        hap(HapSetup, (uint32_t)type << 16 | (uint32_t)req << 8 | (uint8_t)(req == kGetDescriptor ? value >> 8 : value));
    }

    if ((type & 0x60u) == 0x40u) {   /* vendor: the MS OS 2.0 descriptor set */
        ok = type == 0xC0u && req == CFG_USB_MS_VENDOR && index == 7u;
        if (ok) {
            len = copyDesc(kMsOs20, sizeof(kMsOs20));
        }
    } else if ((type & 0x60u) == 0x20u) {   /* CDC-NCM, interface 1 */
        static PA_COLD_DATA const uint8_t kNtb[28] = {28, 0, 1, 0,                       /* 16-bit blocks */
            0x00, 0x08, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0,                                     /* to the PC: 2048 bytes at most, words */
            0x00, 0x08, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0};                                    /* from it, any number of frames */
        switch (req) {
        case 0x80u: len = copyDesc(kNtb, sizeof(kNtb)); break;            /* GET_NTB_PARAMETERS */
        case 0x85u: len = copyDesc(kNtb + 4, 4u); break;                  /* GET_NTB_INPUT_SIZE */
        case 0x83u:                                                       /* GET_NTB_FORMAT: 16 bit */
        case 0x89u: s_ep0[0] = s_ep0[1] = 0u; len = 2u; break;            /* GET_CRC_MODE: none */
        case 0x87u: s_ep0[0] = (uint8_t)Net::kFrameMax; s_ep0[1] = (uint8_t)(Net::kFrameMax >> 8); len = 2u; break;
        case 0x43u:                                                       /* packet filter: every frame here is the PC's */
        case 0x84u: case 0x86u: case 0x88u: case 0x8Au: break;            /* sizes and formats: ours are the smallest there are */
        default:    ok = false; break;
        }
        ok = ok && index == 1u;
    } else if ((type & 0x60u) != 0u) {
        ok = false;
    } else {
        switch (req) {
        case kGetDescriptor:
            switch ((uint8_t)(value >> 8)) {
            case kDescDevice:
                len = copyDesc(kDevDesc, sizeof(kDevDesc));
                if (s_hs) {
                    put16(s_ep0 + 2, 0x0210u);
                    s_ep0[7] = 64u;
                }
                break;
            case kDescConfig: len = s_hs ? hsCfgDesc(kDescConfig, s_pkt) : copyDesc(kCfgDesc, sizeof(kCfgDesc)); break;
            case kDescOther:
                ok  = s_hs;
                len = ok ? hsCfgDesc(kDescOther, s_pkt == 512u ? 64u : 512u) : 0u;
                break;
            case kDescQual: {
                static PA_COLD_DATA const uint8_t kQual[10] = {10, kDescQual, 0x10, 0x02, 0xEF, 0x02, 0x01, 64, 1, 0};
                ok  = s_hs;
                len = ok ? copyDesc(kQual, sizeof(kQual)) : 0u;
                break;
            }
            case kDescBos:    len = copyDesc(kBos, sizeof(kBos)); break;
            case kDescString: len = strDesc((uint8_t)value); ok = len != 0u; break;
            default:          ok = false; break;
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
            s_ep0[0] = index == 2u && s_ncmUp ? 1u : 0u;
            len      = 1u;
            ok       = index <= 2u;
            break;
        case kSetInterface:
            ok = index <= 2u && value <= (index == 2u ? 1u : 0u);
            if (ok && index == 2u) {
                ncmSet(value == 1u);
            }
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

    if (s_hs) {
        hsAnswer(ok, (type & 0x80u) != 0u, len, wlen);
        return;
    }
    s_ssOpen  = ok;
    s_ssAt    = s_ssEnded;
    s_ssTicks = 0u;
    Crit c;   /* the PC may fetch the data at once, and the interrupt of that sets the same registers for the end of the request */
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
    s_link     = 5u;   /* looking for the PC */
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

/* The whole block from its reset state (RM RCC_HBRSTR bit 12), then as after a start. Its own link and PHY reset is not enough: after its
 * clocks were cut, or a cable pulled out of a resting link (PHY register 0x12 at low power), no PC was found, a USB 3.0 cable came
 * up as 2.0 [V] 12-28. */
PA_COLD void ssFresh()
{
    RCC->HBRSTR |= RCC_HBPeriph_USBSS;
    hwOut();
    (void)RCC->HBRSTR;
    RCC->HBRSTR &= ~RCC_HBPeriph_USBSS;
    hwOut();
    (void)RCC->HBRSTR;
    clocksOn();
    linkInit();
    s_ssLog = 0xFFu;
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

/* ---------------------------------------------------------------- USB 2.0 on and off */

/* The two wires are the programmer's too (PB8, PB9). Its port is off them as long as a cable is in, USB 2.0 running or not: it pulls
 * them up (DS 1.4.46: on after every reset), the PC takes that for a device, asks it and shows "not recognised" (12-28). The EVT
 * switches it off before anything else. Off, both float: the PC's own resistors hold them low, no device. */
PA_COLD void debugPort(bool on)
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_AFIO | RCC_HB2Periph_GPIOB, ENABLE);
    AFIO->PCFR1 = (AFIO->PCFR1 & ~(7u << 24)) | (on ? 0u : 4u << 24);
    if (s_wires == on) {
        hap(HapCable, !on);
    }
    s_wires = !on;
}

PA_COLD void hsStart();

/* Off the bus, SuperSpeed stays as it is. */
PA_COLD void hsStop()
{
    NVIC_DisableIRQ(USBHS_IRQn);
    USBHSD->CONTROL = USBHS_UD_CLR_ALL | USBHS_UD_RST_SIE | USBHS_UD_RST_LINK;
    USBHSD->DEV_AD  = 0u;
    s_cfg           = false;
    s_ev            = 0u;
    if (s_ncmUp) {
        ncmSet(false);
    }
}

PA_COLD void testMark()
{
    s_test      = 3u;
    s_testMs    = millis();
    s_testCfgMs = millis();
    s_testR0    = s_hsResets;
    s_testS0    = s_hsSetups;
}

PA_COLD void testEnd()
{
    if (s_test > 1u) {
        s_test = 0u;
        Acq::rest(false);
        s_way = WayEvt;
    }
}

/* Every 10 ms. A round is good when the PC has configured the unit and it stays so for 300 ms; 5 s at most. */
PA_COLD void testTick()
{
    if (s_test == 2u) {
        if (msSince(s_testMs) < 500u) {
            return;
        }
        if (s_testI >= WayN * kTryN) {   /* done: the way that did best, never the one without the sampling */
            uint8_t best = WayEvt;
            best = s_try[WayOld].ok > s_try[best].ok ? (uint8_t)WayOld : best;
            best = s_try[WayFull].ok > s_try[best].ok ? (uint8_t)WayFull : best;
            testEnd();
            s_way = best;
            hsStart();
            return;
        }
        s_way = (uint8_t)(s_testI / kTryN);
        Acq::rest(s_way == WayQuiet && !Relay::k1Closed());
        hsStart();
        testMark();
        return;
    }
    HsTry         &t = s_try[s_way];
    const uint16_t f = USBHSD->FRAME_NO;
    f != s_frame ? t.heard++ : t.deaf++;
    s_frame = f;
    if (USBHSD->INT_FG & USBHS_UDIF_FIFO_OV) {
        t.over++;
        USBHSD->INT_FG = USBHS_UDIF_FIFO_OV;
    }
    if (!s_cfg) {
        s_testCfgMs = millis();   /* since then configured */
    }
    const bool ok = s_cfg && msSince(s_testCfgMs) >= 300u;
    if (ok || msSince(s_testMs) >= 5000u) {
        t.n++;
        t.ok     = (uint8_t)(t.ok + ok);
        t.resets = (uint16_t)(t.resets + s_hsResets - s_testR0);
        t.setups = (uint16_t)(t.setups + s_hsSetups - s_testS0);
        s_testI++;
        s_test   = 2u;
        s_testMs = millis();
        hsStop();
    }
}

PA_COLD void hsOn()
{
    NVIC_DisableIRQ(USBSS_LINK_IRQn);
    NVIC_DisableIRQ(USBSS_IRQn);
    USBSSD->USB_CONTROL = USBSS_FORCE_RST;
    USBSSD->LINK_CFG |= LINK_PHY_RESET | U3_LINK_RESET;
    s_ev         = 0u;
    s_restartDue = false;
    s_hsReset = false;
    s_ssOff   = 1u;
    if (s_test == 1u) {
        s_way = WayOld;
        s_testI = 0u;
        memset(s_try, 0, sizeof(s_try));
        testMark();
    }
    hsStart();
}

PA_COLD void hsStart()
{
    hap(HapOn, s_way);
    s_hsReset = false;
    RCC_UTMIcmd(ENABLE);
    RCC_HBPeriphClockCmd(RCC_HBPeriph_USBHS, ENABLE);
    if (s_way != WayOld) {   /* the whole block from its reset state (RM RCC_HBRSTR bit 11) */
        RCC->HBRSTR |= RCC_HBPeriph_USBHS;
        hwOut();
        (void)RCC->HBRSTR;
        RCC->HBRSTR &= ~RCC_HBPeriph_USBHS;
        hwOut();
        (void)RCC->HBRSTR;
    }
    USBHSD->CONTROL = USBHS_UD_RST_LINK | USBHS_UD_PHY_SUSPENDM;   /* EVT USBHS_Device_Init */
    USBHSD->INT_EN  = USBHS_UDIE_BUS_RST | USBHS_UDIE_SUSPEND | USBHS_UDIE_TRANSFER | USBHS_UDIE_LINK_RDY;
    s_pkt           = 512u;
    hsEpInit();
    s_hs              = true;
    s_hsSeen          = 0u;
    USBHSD->BASE_MODE = s_way == WayFull ? USBHS_UD_SPEED_FULL : USBHS_UD_SPEED_HIGH;
    hwOut();
    USBHSD->CONTROL   = USBHS_UD_DEV_EN | USBHS_UD_DMA_EN | USBHS_UD_PHY_SUSPENDM;
    NVIC_SetPriority(USBHS_IRQn, 0xB0u);   /* after the ADC's and the DAC slot's */
    NVIC_EnableIRQ(USBHS_IRQn);
}

/* EVT USBSS_Device_Init(DISABLE): out of its reset, then its clocks and its PLL off. Left running it stood beside the USB 2.0 receiver, which
 * did not hear the PC's first packets (12-28); in the loader, which works on the same cable, it never runs. 10 ms after hsOn(). */
PA_COLD void ssOff()
{
    USBSSD->USB_CONTROL &= ~USBSS_FORCE_RST;
    USBSSD->LINK_CFG &= ~(LINK_PHY_RESET | U3_LINK_RESET);
    RCC_HBPeriphClockCmd(RCC_HBPeriph_USBSS, DISABLE);
    RCC_PIPECmd(DISABLE);
    RCC->CTLR &= ~RCC_USBSS_PLLON;
    s_ssOff = 2u;
}

PA_COLD void hsOff()
{
    hsStop();
    testEnd();
    s_hs = false;
    hap(HapOff);
    RCC_HBPeriphClockCmd(RCC_HBPeriph_USBHS, DISABLE);   /* as after a start: USB 2.0 off while SuperSpeed looks */
    RCC->CTLR = (RCC->CTLR & ~RCC_USBHS_PLLON) | RCC_USBSS_PLLON;   /* coldTask() goes on when it has locked */
    s_restarts++;
    s_t0    = micros();
    s_st    = St::ResetHold;
    s_fails = 0u;
}

/* SuperSpeed first. No such port on the cable: USB 2.0, and it stays until the cable goes. The PC takes its time to know a device:
 * going back and forth meanwhile was seen as a device that comes and goes (12-28). SuperSpeed gets another try only on a cable where such
 * a port has answered, with the bus asleep and no PC on it, each after twice the time. */
/* The PC asks, we say NRDY, a moment later ERDY. When the ERDY goes out just before the NRDY, the PC takes it for nothing and waits for
 * the next one for good (USB 3.2 8.10.1: a device sends ERDY again when no answer comes). 1 request in 150 while the stream ran, and
 * 3 of 195 starts without network and console [V] 12-28. RX at ACK: the end of the request is what it waits for, else the data. */
PA_COLD void ssAgain()
{
    if (!s_ssOpen) {
        return;
    }
    Crit c;
    if (s_ssEnded != s_ssAt) {
        s_ssOpen = false;
        return;
    }
    if (++s_ssTicks < 2u) {
        return;
    }
    s_ssTicks = 0u;
    s_ssResent++;
    if ((USBSSD->UEP0_RX_CTRL & USBSS_EP0_RX_STALL) == 0u && (USBSSD->UEP0_RX_CTRL & USBSS_EP0_RX_ACK) != 0u) {
        USBSSD->UEP0_RX_CTRL |= USBSS_EP0_RX_ERDY;
    } else {
        USBSSD->UEP0_TX_CTRL |= USBSS_EP0_TX_ERDY;
    }
}

PA_COLD void hsTick()
{
    if (!s_hs) {
        ssAgain();
    }
    if (digitalRead(PIN_USB_DET) == 0) {
        s_noCable = (uint8_t)(s_noCable + (s_noCable < 255u ? 1u : 0u));
        if (s_noCable == CFG_USB_OUT_TICKS && s_hs) {
            hsOff();
        }
        if (s_noCable == CFG_USB_OUT_TICKS) {
            debugPort(true);
            hap(HapOut);
        }
        if (s_noCable >= CFG_USB_OUT_TICKS) {
            s_ssSeen = false;
            s_hsWait = CFG_USB_HS_WAIT_MS;
        }
        s_hsMs = millis();
        return;
    }
    if (s_noCable != 0u || !s_wires) {
        const bool in = s_noCable >= CFG_USB_OUT_TICKS;
        s_noCable     = 0u;
        debugPort(false);
        if (in && !s_hs) {   /* a new cable: SuperSpeed from its reset state, whatever the last one left */
            restartBegin();
            s_fails = 0u;
            return;
        }
    }
    if (!s_hs) {
        const uint8_t v = (uint8_t)(s_link | (s_lowPower ? 0x80u : 0u));
        if (v != s_ssLog) {
            s_ssLog = v;
            hap(HapSs, v);
        }
    }
    if (s_hs) {
        if (s_ssOff == 1u) {
            ssOff();
        } else if (s_ask == 3u) {
            s_ask = 0u;
            hsOff();
            s_hsMs = millis();
            return;
        }
        if (s_test > 1u) {
            testTick();
            s_hsMs = millis();
            return;
        }
        if (!s_cfg) {   /* bit 23 at 480 Mbit/s, 22 a transfer not served, 17 asleep; then endpoint 0's receive and send registers */
            const uint32_t v = (uint32_t)((USBHSD->MIS_ST & 0x86u) | ((USBHSD->INT_FG & USBHS_UDIF_RTX_ACT) ? 0x40u : 0u)) << 16 |
                               (uint32_t)USBHSD->UEP0_RX_CTRL << 8 | USBHSD->UEP0_TX_CTRL;
            if (v != s_hsSeen) {
                s_hsSeen = v;
                hap(HapState, v);
            }
        }
        if (s_cfg || !s_ssSeen || !(USBHSD->MIS_ST & USBHS_UDMS_SUSPEND)) {
            s_hsMs = millis();
        } else if (msSince(s_hsMs) >= s_hsWait) {
            hsOff();
            s_hsWait = s_hsWait < CFG_USB_HS_WAIT_MAX_MS / 2u ? 2u * s_hsWait : CFG_USB_HS_WAIT_MAX_MS;
            s_hsMs   = millis();
        }
        return;
    }
    if (s_link <= 3u && s_ask != 2u) {
        s_hsMs = millis();
        return;
    }
    if (s_ask != 2u && msSince(s_hsMs) < (s_ssSeen ? CFG_USB_SS_SEEN_MS : CFG_USB_SS_WAIT_MS)) {
        return;
    }
    if (!(RCC->CTLR & RCC_USBHS_PLLON)) {
        RCC->CTLR |= RCC_USBHS_PLLON;
    } else if (RCC->CTLR & RCC_USBHS_PLLRDY) {
        s_ask = 0u;
        hsOn();
        s_hsMs = millis();
    }
}

PA_COLD void coldTask()
{
    const uint32_t ev = s_ev;
    if (s_st == St::ResetHold) {
        if (s_ssOff != 0u) {
            if (RCC->CTLR & RCC_USBSS_PLLRDY) {
                ssFresh();
                s_ssOff = 0u;
            }
            return;
        }
        if (usSince(s_t0) >= CFG_USB_RESET_US) {
            ssFresh();
        }
        return;
    }
    if (s_st != St::Up) {
        return;
    }
    if (msSince(s_hsTickMs) >= CFG_USB_TICK_MS) {
        s_hsTickMs = millis();
        hsTick();
        if (s_st != St::Up) {
            return;
        }
    }
    if (s_hs && s_hsReset) {
        Crit c;
        s_hsReset = false;
        s_hsResets++;
        if (s_way == WayOld) {
            hsEpInit();
        }
    }
    if (ev & kEvSetup & s_ev) {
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
    if (s_ncmUp && !s_cfg) {   /* unplugged, or the bus was reset */
        ncmSet(false);
    }
    if (s_noteN != 0u && !s_noteBusy && s_cfg) {
        ncmNote();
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
        if (s_hs) {
            USBHSD->UEP2_RX_CTRL = USBHS_UEP_R_RES_ACK;
        } else {
        USBSSD->EP2_RX.UEP_RX_DMA            = (uint32_t)s_cmdRx;
        USBSSD->EP2_RX.UEP_RX_CHAIN_MAX_NUMP = 1u;   /* next command; ERDY goes out by itself */
        }
    }
    if (s_cfg && !s_replyBusy && s_rlen[s_rq % CFG_USB_REPLY_BUFS] != 0u) {   /* console text to the host */
        Crit c;
        const uint32_t b = s_rq % CFG_USB_REPLY_BUFS;
        if (s_rq == s_wq) {   /* sending the one being filled: text goes on in the next */
            s_wq++;
            s_rlen[s_wq % CFG_USB_REPLY_BUFS] = 0u;
        }
        s_replyBusy             = true;
        if (s_hs) {
            hsTxAdd(2u, s_reply[b], s_rlen[b]);
            if (s_rlen[b] % 64u == 0u) {
                hsTxAdd(2u, s_reply[b], 0u);
            }
        } else {
            ssSend(2u, s_reply[b], 1u, s_rlen[b]);   /* under 1024: a short packet ends the host's read */
        }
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
PA_COLD_DATA const char kFmtHs[] = "  link USB 2.0, %u Mbit/s, addr %u, %s; resets %lu, repeats %lu\r\n";
PA_COLD_DATA const char kHap[][11] = {"?", "wires USB", "cable out", "on", "off", "reset", "setup", "stall", "address", "configured", "state", "USB 3.0"};
PA_COLD_DATA const char kFmtHsSum[] = "  USB 2.0: %lu resets, %lu requests, SuperSpeed port %u, empty interrupts %lu\r\n";
PA_COLD_DATA const char kFmtSs[] = "  USB 3.0: %lu requests, %lu ended, asked again %lu, now %08lx tx %08lx rx %08lx\r\n";
PA_COLD_DATA const char kFmtHap[] = "    %lu ms ago  %s %06lx\r\n";
PA_COLD_DATA const char kFmtHsEp[] = "  network rx %02x tx %02x, last %u, block %u, queue %u, flags %02x; last bad %lu B %08lx\r\n";
PA_COLD_DATA const char kFmtStream[] = "  stream %lu frames %lu KB, %lu samples, lost %lu, late %lu, idle %lu\r\n";
PA_COLD_DATA const char kFmtCmd[] = "  cmd %lu, reply %lu B, dropped %lu\r\n";
PA_COLD_DATA const char kFmtNcm[] = "  network %s, frames in %lu, out %lu, bad %lu\r\n";
PA_COLD_DATA const char kOpen[] = "open, http://10.77.0.1";
PA_COLD_DATA const char kClosed[] = "closed";
PA_COLD_DATA const char kFmtErr[] = "  errors fifo %lu, setup %lu, ep %lu; restarts %lu, hot %lu, warm %lu, lmp %lu\r\n";
PA_COLD_DATA const char kSs[] = "SuperSpeed 5G";
PA_COLD_DATA const char kNoLink[] = "no link";
PA_COLD_DATA const char kCfgd[] = "configured";
PA_COLD_DATA const char kNotCfgd[] = "not configured";
PA_COLD_DATA const char kOff[] = "  usb off\r\n";
PA_COLD_DATA const char kFmtPll[] = "USBSS PLL not locked";
PA_COLD_DATA const char kFmtClk[] = "PLL %u, clock %u";
PA_COLD_DATA const char kFmtOk[] = "%s, %s, chip v%lu";

PA_COLD_DATA const char kWay[][16] = {"as 0.1.5", "as WCH", "sampling off", "12 Mbit/s"};
PA_COLD_DATA const char kFmtTry[] = "  %s: %u of %u, resets %u, requests %u, heard %u, deaf %u, overflow %u\r\n";
PA_COLD_DATA const char kTest[] = "  USB 2.0 test %u, round %u; now %s\r\n";

PA_COLD void cmdUsb(uint8_t argc, char **argv)
{
    if (argc > 1u && strcmp(argv[1], "test") == 0) {
        s_test = 1u;
    } else if (argc > 1u && (argv[1][0] == '2' || argv[1][0] == '3')) {
        s_ask = (uint8_t)(argv[1][0] - '0');
    }
    Debug::printf(kTest, (unsigned)s_test, (unsigned)s_testI, kWay[s_way]);
    for (uint8_t w = 0u; w < WayN; w++) {
        const HsTry &t = s_try[w];
        if (t.n != 0u) {
            Debug::printf(kFmtTry, kWay[w], (unsigned)t.ok, (unsigned)t.n, (unsigned)t.resets, (unsigned)t.setups, (unsigned)t.heard,
                          (unsigned)t.deaf, (unsigned)t.over);
        }
    }
    if (s_st == St::Off || s_st == St::PllWait) {
        Debug::print(kOff);
        return;
    }
    if (s_hs) {
        Debug::printf(kFmtHs, (USBHSD->MIS_ST & USBHS_UDMS_HS_MOD) ? 480u : 12u, (unsigned)USBHSD->DEV_AD, s_cfg ? kCfgd : kNotCfgd,
                      (unsigned long)s_hsResets, (unsigned long)s_hsTog);
        Debug::printf(kFmtHsEp, (unsigned)USBHSD->UEP4_RX_CTRL, (unsigned)USBHSD->UEP4_TX_CTRL, (unsigned)USBHSD->UEP4_RX_LEN,
                      (unsigned)s_rxN, (unsigned)s_tx[3].n, (unsigned)USBHSD->INT_FG, (unsigned long)s_badN, (unsigned long)s_badHead);
    }
    Debug::printf(kFmtHsSum, (unsigned long)s_hsResets, (unsigned long)s_hsSetups, s_ssSeen ? 1u : 0u, (unsigned long)s_hsExtra);
    if (!s_hs && s_ssOff == 0u) {
        Debug::printf(kFmtSs, (unsigned long)s_ssAsked, (unsigned long)s_ssEnded, (unsigned long)s_ssResent, (unsigned long)USBSSD->USB_STATUS,
                      (unsigned long)USBSSD->UEP0_TX_CTRL, (unsigned long)USBSSD->UEP0_RX_CTRL);
    }
    const uint32_t now = millis(), n = s_hsLogN;
    for (uint32_t i = n > 40u ? n - 40u : 0u; i < n; i++) {
        const HsLog    e = s_hsLog[i % 40u];
        const uint32_t k = e.a >> 24;
        Debug::printf(kFmtHap, (unsigned long)(now - e.ms), k <= HapSs ? kHap[k] : kHap[0], (unsigned long)(e.a & 0xFFFFFFu));
    }
    const uint8_t l = s_link;
    const bool    u = l <= 3u && s_lmpOk != 0u;
    if (!s_hs) Debug::printf(kFmtLink, l < 12u ? kLinkName[l] : "?", u ? kSs : kNoLink,
                  (unsigned long)(s_ssOff ? 0u : (USBSSD->USB_CONTROL >> 24) & 0x7Fu), s_cfg ? kCfgd : kNotCfgd);
    Debug::printf(kFmtStream, (unsigned long)s_frames, (unsigned long)(s_bytes >> 10), (unsigned long)s_samples,
                  (unsigned long)s_lostTotal, (unsigned long)s_bad, (unsigned long)s_idles);
    Debug::printf(kFmtCmd, (unsigned long)s_cmds, (unsigned long)s_replyBytes, (unsigned long)s_teeDrop);
    Debug::printf(kFmtNcm, s_ncmUp ? kOpen : kClosed, (unsigned long)s_ncmIn, (unsigned long)s_ncmOut, (unsigned long)s_ncmBad);
    Debug::printf(kFmtErr, (unsigned long)s_fifoErr, (unsigned long)s_setupLost, (unsigned long)s_unknownEp,
                  (unsigned long)s_restarts, (unsigned long)s_hotRst, (unsigned long)s_warmRst, (unsigned long)s_lmpOk);
}

PA_COLD_DATA const char kName[] = "usb";
PA_COLD_DATA const char kHelp[] = "usb [2|3]: link, speed, bytes, errors; go to USB 2.0 or 3.0";

}  // namespace

namespace Usb {

PA_COLD Ladder::Status begin()
{
    s_chip = (DBGMCU_GetCHIPID() >> 4) & 0x0Fu;   /* EVT main.c */
    if (!(RCC->CTLR & RCC_USBSS_PLLON)) {
        if (!(RCC->CTLR & RCC_USBHS_PLLON)) {
            RCC->PLLCFGR2 &= ~(0x1F00u | 0x000Fu);   /* USB 2.0: 25 MHz crystal, not divided */
        }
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
/* A DAC write may start: nothing is out, or the PC does not ask for it. Interrupts off. */
bool writeMayStart()
{
    if (s_out == 0u) {
        return true;
    }
    const uint32_t now = micros();
    for (uint32_t ep = 1u; ep <= 4u; ep++) {
        if ((s_out >> ep & 1u) == 0u) {
            continue;
        }
        if (now - s_goUs[ep - 1u] < CFG_USB_TURN_US && (s_hs || (ssTx(ep).UEP_TX_ST & USBSS_EP_TX_CHAIN_EN_MASK) != 0u)) {
            return false;
        }
        s_out = (uint8_t)(s_out & ~(1u << ep));
    }
    return true;
}

/* The write is over: what waited goes. Interrupts off. */
void writeOver()
{
    if (Spi2::inSlot()) {
        return;
    }
    const uint32_t h = s_held;
    s_held           = 0u;
    for (uint32_t ep = 1u; ep <= 4u; ep++) {
        if ((h >> ep & 1u) != 0u && s_tx[ep - 1u].n != 0u) {
            hsTxGo(ep);
        }
        const uint32_t n = s_sqN[ep - 1u];
        for (uint32_t k = 0u; k < n; k++) {
            ssGo(ep, s_sq[ep - 1u][k]);
        }
        s_sqN[ep - 1u] = 0u;
    }
}

void task()
{
    const St st = s_st;
    if (s_held != 0u || (s_sqN[0] | s_sqN[1] | s_sqN[2] | s_sqN[3]) != 0u) {   /* a write that never came to its end */
        Crit c;
        writeOver();
    }
    if (st == St::Up && s_cfg) {
        streamTask();
        if (s_ncmRx && s_ncmUp) {
            s_ncmRx = false;
            ncmTake(s_ncmRxN);
            ncmArm();   /* the PC waits until now, nothing is lost */
        }
    }
    if (st == St::ResetHold || (st == St::Up && (msSince(s_hsTickMs) >= CFG_USB_TICK_MS || s_ev != 0u || s_cmdReady || (s_ncmUp && !s_cfg) || (s_noteN != 0u && !s_noteBusy) || (!s_replyBusy && s_rlen[s_rq % CFG_USB_REPLY_BUFS] != 0u)))) {
        coldTask();
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {kName, kHelp, cmdUsb},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Usb
