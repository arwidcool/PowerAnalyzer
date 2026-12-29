/*
 * board/Eth.cpp - see Eth.h.
 */
#include "board/Eth.h"
#include "shared_mailbox.hpp"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/CapModel.h"
#include "board/DacSlot.h"
#include "board/FrameTurn.h"
#include "board/Logic.h"
#include "board/PassMeter.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/Settings.h"
#include "board/Spi2.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_faults.h"
#include "board_pins.h"
#include "net/Net.h"
#include "net/RxRing.h"
#include "net/Services.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Fmt.h"
#include "system/Hal.h"

namespace {

/* ---------------------------------------------------------------- descriptors (RM 31.8) */

struct Desc {
    volatile uint32_t status, ctrl, buf, next;
};
constexpr uint32_t kOwn = 0x80000000u;
static_assert(kOwn == RxRing::kOwn, "RM 31.8");
constexpr uint32_t kTxLs = 0x20000000u, kTxFs = 0x10000000u, kTxCic = 0x00C00000u, kTxTch = 0x00100000u, kTxIc = 0x40000000u;
constexpr uint32_t kRxRch = 0x4000u;

static_assert(CFG_ETH_BUF_BYTES % 32u == 0u && CFG_ETH_BUF_BYTES >= Net::kFrameMax + 4u, "frame and CRC, DMA alignment");

Desc     s_txD[CFG_ETH_TX_BUFS] __attribute__((aligned(32)));
Desc     s_rxD[CFG_ETH_RX_BUFS] __attribute__((aligned(32)));
uint8_t  s_ethTx[CFG_ETH_TX_BUFS][CFG_ETH_BUF_BYTES] __attribute__((aligned(32)));
uint8_t  s_ethRx[CFG_ETH_RX_BUFS + CFG_ETH_RX_SPARE][CFG_ETH_RX_BYTES] __attribute__((aligned(32)));
uint32_t s_txI, s_rxI, s_rxErr, s_rxFull, s_rxLost;
constexpr uint32_t kRxSpan = 1u + CFG_ETH_RX_SPARE;
static_assert(kRxSpan * CFG_ETH_RX_BYTES >= Net::kFrameMax + 4u && CFG_ETH_RX_BYTES % 32u == 0u, "a frame fits in its buffers");

inline void barrier() { __asm volatile("fence rw, rw"); }   /* the DMA sees the data before the OWN bit */

/* Frames sent and DAC writes take turns (FrameTurn.h). All of it with interrupts off. */
FrameTurn s_turn;
uint32_t  s_txDone;    /* the oldest descriptor in use */
uint32_t  s_txGive;    /* the next one for the DMA */
uint32_t  s_txWait;    /* filled, not given yet */
uint32_t  s_strayRow, s_again;
struct { uint32_t stray, again, rekick; } s_txN;   /* interrupts without a sent frame, asked again, kicked again */
bool      s_link, s_100;

struct Quiet {
    uint32_t g;
    Quiet() : g(Hal::irqDisable()) {}
    ~Quiet() { Hal::irqRestore(g); }
};

inline uint32_t txState() { return ETH->DMASR >> 20 & 7u; }

uint32_t txEnds()
{
    uint32_t n = 0u;
    while (n < s_turn.out && (s_txD[s_txDone].status & kOwn) == 0u) {
        s_txDone = (s_txDone + 1u) % CFG_ETH_TX_BUFS;
        n++;
    }
    if (n != 0u) {
        s_turn.ended(micros(), n);
    }
    return n;
}

void kick()
{
    barrier();
    ETH->DMASR   = ETH_DMASR_TBUS;
    ETH->DMATPDR = 0u;
}

/* The next frame to the DMA. At once, one behind another, only with the bench switch. */
void txGive()
{
    const bool all = !DacSlot::framesApart();
    if (s_txWait == 0u || !(all || s_turn.mayGive(txState(), Spi2::inSlot()))) {
        return;
    }
    do {
        Desc &d = s_txD[s_txGive];
        s_turn.given(micros(), FrameTurn::wireUs(d.ctrl, s_100));
        barrier();
        d.status = kOwn | kTxIc | kTxLs | kTxFs | kTxTch | (CFG_ETH_HW_CSUM ? kTxCic : 0u);
        s_txGive = (s_txGive + 1u) % CFG_ETH_TX_BUFS;
        s_txWait--;
    } while (all && s_txWait != 0u);
    kick();
}

uint8_t *txBuf()
{
    Quiet q;
    return s_txWait + s_turn.out >= CFG_ETH_TX_BUFS || (s_txD[s_txI].status & kOwn) != 0u ? nullptr : s_ethTx[s_txI];
}

void txSend(uint16_t len)
{
    s_txD[s_txI].ctrl = len;
    Quiet q;
    s_txI = (s_txI + 1u) % CFG_ETH_TX_BUFS;
    s_txWait++;
    (void)txEnds();
    txGive();
}

void rxTask()
{
    for (uint8_t k = 0; k < CFG_ETH_RX_BUFS; k++) {
        const RxRing::Next f = RxRing::next([](uint32_t i) { return (uint32_t)s_rxD[(s_rxI + i) % CFG_ETH_RX_BUFS].status; }, kRxSpan, CFG_ETH_RX_BYTES);
        uint32_t           m = f.bufs;   /* the buffers of this frame */
        if (m == 0u) {
            break;
        }
        barrier();
        const uint32_t n = f.n;
        if (n != 0u) {
            if (s_rxI + m > CFG_ETH_RX_BUFS) {
                memcpy(s_ethRx[CFG_ETH_RX_BUFS], s_ethRx[0], (s_rxI + m - CFG_ETH_RX_BUFS) * CFG_ETH_RX_BYTES);
            }
            Net::input(s_ethRx[s_rxI], (uint16_t)(n - 4u));
        } else {
            s_rxErr++;
        }
        for (; m != 0u; m--) {
            s_rxD[s_rxI].status = kOwn;
            s_rxI               = (s_rxI + 1u) % CFG_ETH_RX_BUFS;
        }
    }
    if (ETH->DMASR & ETH_DMASR_RBUS) {
        s_rxFull++;
        barrier();
        ETH->DMASR   = ETH_DMASR_RBUS;
        ETH->DMARPDR = 0u;
    }
}

PA_COLD void descInit()
{
    for (uint32_t i = 0; i < CFG_ETH_TX_BUFS; i++) {
        s_txD[i].status = kTxTch;
        s_txD[i].ctrl   = 0u;
        s_txD[i].buf    = (uint32_t)s_ethTx[i];
        s_txD[i].next   = (uint32_t)&s_txD[(i + 1u) % CFG_ETH_TX_BUFS];
    }
    for (uint32_t i = 0; i < CFG_ETH_RX_BUFS; i++) {
        s_rxD[i].ctrl   = kRxRch | CFG_ETH_RX_BYTES;
        s_rxD[i].buf    = (uint32_t)s_ethRx[i];
        s_rxD[i].next   = (uint32_t)&s_rxD[(i + 1u) % CFG_ETH_RX_BUFS];
        s_rxD[i].status = kOwn;
    }
    s_txI = s_rxI = s_txDone = s_txGive = s_txWait = 0u;
    s_turn.clear();
    barrier();
    ETH->DMATDLAR = (uint32_t)s_txD;
    ETH->DMARDLAR = (uint32_t)s_rxD;
}

/* ---------------------------------------------------------------- bring-up and PHY, one step per pass */

enum class St : uint8_t { Off, Pll, SoftRst, Phy, Up, Dead };

/* PHY registers, EVT eth_driver.h. Page in register 0x1F; 0-15 are the standard ones. */
constexpr uint8_t kBcr = 0u, kBsr = 1u, kAnlpar = 5u, kAner = 6u, kEsd = 0x14u, kMask7 = 0x13u, kCtl1 = 0x19u,
                  kStat = 0x1Au, kValid99 = 0x1Bu, kPage = 0x1Fu;
constexpr uint16_t kBcrReset = 0x8000u, kBcr100 = 0x2000u, kBcrAn = 0x1000u;
constexpr uint16_t kBsrAnDone = 0x0020u, kBsrLink = 0x0004u;

St          s_st = St::Off;
uint32_t    s_miiUs, s_lookMs, s_pnMs;
uint32_t    s_waitMs;              /* phyPoll() goes on this long after s_lookMs */
uint16_t    s_pc;                  /* where the PHY sequence goes on */
uint16_t    s_rd;                  /* last value read */
uint16_t    s_bcr, s_bsr;
uint8_t     s_missed, s_esd;
bool        s_phyReady, s_valid, s_pnWait, s_full, s_ipSet, s_miiDead;
uint32_t    s_links, s_phyResets, s_rng;
char        s_host[20], s_inst[20], s_txtSer[32], s_txtFw[40];
const char *s_txt[5];

PA_COLD uint32_t rnd()   /* xorshift, stirred with the time of every call */
{
    s_rng ^= micros() * 2654435761u;
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    if (s_rng == 0u) {
        s_rng = 0x6D2B79F5u;
    }
    return s_rng;
}

PA_COLD void macAddr(uint8_t mac[6])   /* factory address in ROM, last byte first (EVT WCHNET_GetMacAddr) */
{
    const volatile uint8_t *p = reinterpret_cast<const volatile uint8_t *>(0x1FFFF7E8u);
    for (uint8_t i = 0; i < 6u; i++) {
        mac[i] = p[5u - i];
    }
    mac[0] = (uint8_t)(mac[0] & 0xFEu);   /* never a group address */
}

void mii(uint8_t reg, bool write, uint16_t v)
{
    ETH->MACMIIDR = v;
    ETH->MACMIIAR = ((uint32_t)CFG_ETH_PHY_ADDR << 11) | ((uint32_t)reg << 6) | (write ? 2u : 0u) | 1u;   /* HCLK / 42 */
    s_miiUs       = micros();
}

PA_COLD void macConfig()
{
    uint8_t mac[6];
    macAddr(mac);
    ETH->MACCR     = 0u;   /* watchdog and jabber on, receive checksum check off: net/Net checks */
    ETH->MACFFR    = 0u;   /* our address, broadcast, and MACA1 exactly */
    ETH->MACHTHR   = 0u;
    ETH->MACHTLR   = 0u;
    ETH->MACFCR    = 0u;
    ETH->MACVLANTR = 0u;
    ETH->DMAOMR    = 0x00200000u;   /* transmit store and forward: needed for the checksum insertion */
    ETH->MACA0HR   = ((uint32_t)mac[5] << 8) | mac[4];
    ETH->MACA0LR   = ((uint32_t)mac[3] << 24) | ((uint32_t)mac[2] << 16) | ((uint32_t)mac[1] << 8) | mac[0];
    ETH->MACA1HR   = 0x80000000u | (0xFBu << 8);   /* 01:00:5E:00:00:FB, mDNS */
    ETH->MACA1LR   = 0x005E0001u;
    ETH->MACIMR    = ETH_MACIMR_TSTIM | ETH_MACIMR_PMTIM;   /* the end of a sent frame is the only interrupt */
    ETH->MMCTIMR   = ETH_MMCTIMR_TGFM | ETH_MMCTIMR_TGFMSCM | ETH_MMCTIMR_TGFSCM;
    ETH->MMCRIMR   = ETH_MMCRIMR_RGUFM | ETH_MMCRIMR_RFAEM | ETH_MMCRIMR_RFCEM;
    descInit();
    ETH->DMASR     = ETH_DMASR_TS | ETH_DMASR_NIS;
    ETH->DMAIER    = ETH_DMAIER_NISE | ETH_DMAIER_TIE;
    NVIC_SetPriority(ETH_IRQn, 0xC0u);   /* after the ADC's and the DAC slot's */
    NVIC_EnableIRQ(ETH_IRQn);
}

PA_COLD void macLink()
{
    volatile uint32_t *const tune = reinterpret_cast<volatile uint32_t *>(0x4002A00Cu);   /* EVT PHY_PARA_CFG, not in the RM */
    *tune = 0xFFFFFu;
    *tune = 0xFFFFFu;
    *tune = 0xFFFFFu;
    *tune = 0xC2000u;
    uint32_t cr = ETH->MACCR & ~(0x800u | (3u << 14));
    cr |= (s_full ? 0x800u : 0u) | (s_100 ? 0x4000u : 0u);
    ETH->MACCR  = cr | 0x8u;                  /* transmitter */
    ETH->DMAOMR |= ETH_DMAOMR_FTF;
    ETH->MACCR  = cr | 0x8u | 0x4u;           /* receiver */
    ETH->DMAOMR |= 0x2000u | 0x2u;            /* both DMA sides */
}

void linkDown()
{
    if (s_link) {
        s_link = false;
        Net::link(false);
    }
    s_valid  = false;
    s_missed = 0u;
}

/* The PHY sequence. Each MDIO transfer ends the pass; the next pass goes on behind it. */
#define MII_RD(reg)                            \
    do {                                       \
        mii((reg), false, 0u);                 \
        s_pc = (uint16_t)__LINE__;             \
        return;                                \
    case __LINE__:                             \
        s_rd = (uint16_t)ETH->MACMIIDR;        \
    } while (0)
#define MII_WR(reg, v)                         \
    do {                                       \
        mii((reg), true, (uint16_t)(v));       \
        s_pc = (uint16_t)__LINE__;             \
        return;                                \
    case __LINE__:;                            \
    } while (0)
#define STEP_UNTIL(cond)                       \
    do {                                       \
        s_pc = (uint16_t)__LINE__;             \
        return;                                \
    case __LINE__:                             \
        if (!(cond)) {                         \
            return;                            \
        }                                      \
    } while (0)

/* Until the PHY answers. In RAM: the boot walk runs it before the cache is on. */
void phyStart()
{
    switch (s_pc) {
    case 0:
        MII_RD(kBcr);
        MII_WR(kBcr, s_rd | kBcrReset);
        s_lookMs = millis();
        STEP_UNTIL(msSince(s_lookMs) >= CFG_ETH_PHY_RESET_MS);
        MII_WR(kPage, 7u);
        MII_RD(kMask7);
        MII_WR(kMask7, s_rd | 0x0200u);   /* LEDs on */
        MII_WR(kPage, 0u);
        MII_RD(kBsr);
        if (s_rd == 0u || s_rd == 0xFFFFu) {   /* nobody on the bus: all ones */
            s_pc = 0u;
            return;
        }
        s_phyReady = true;
        break;
    default:
        break;
    }
    s_pc = 0u;
}

/* The link, from flash: a step a millisecond, about 8 of them every CFG_ETH_POLL_MS. */
PA_COLD_SEC void phyPoll()
{
    switch (s_pc) {
    case 0:
        for (;;) {   /* every step leaves by return */
            s_lookMs = millis();
            s_waitMs = CFG_ETH_POLL_MS;
            STEP_UNTIL(true);
            MII_WR(kPage, 0u);
            MII_RD(kBsr);          /* the link bit keeps a drop until it is read */
            MII_RD(kBsr);
            s_bsr = s_rd;
            MII_RD(kBcr);
            s_bcr = s_rd;
            if (!(s_bsr & kBsrLink)) {   /* EVT WCHNET_CheckPHYPN: the pair may be swapped */
                linkDown();
                MII_RD(kStat);
                if (!(s_rd & (1u << 4)) || (!(s_bcr & kBcrAn) && (s_bcr & kBcr100))) {
                    s_pnWait = false;
                } else if (!s_pnWait) {
                    s_pnWait = true;
                    s_pnMs   = millis();
                } else if (msSince(s_pnMs) >= CFG_ETH_PN_MS) {
                    s_pnWait = false;
                    MII_RD(kAner);
                    if ((s_rd & 1u) == 0u || !(s_bcr & kBcrAn)) {
                        MII_RD(kCtl1);
                        MII_WR(kCtl1, s_rd | 1u);
                    }
                }
                continue;
            }
            s_pnWait = false;
            if (!s_link) {
                MII_RD(kAnlpar);
                if ((s_bcr & kBcrAn) && s_rd != 0u && !(s_bsr & kBsrAnDone)) {
                    continue;   /* still negotiating */
                }
                MII_RD(kStat);
                s_100  = (s_rd & (1u << 3)) != 0u;
                s_full = (s_rd & (1u << 1)) != 0u;
                macLink();
                s_link = true;
                s_esd = s_missed = 0u;
                s_links++;
                Net::link(true);
                continue;
            }
            if (!s_valid && !(s_bcr & kBcr100)) {
                s_valid = true;
            }
            if (!s_valid) {       /* EVT WCHNET_CheckLinkVaild */
                MII_WR(kPage, 99u);
                MII_RD(kValid99);
                s_missed = s_rd & (1u << 2) ? 0u : (uint8_t)(s_missed + 1u);
                MII_WR(kPage, 0u);
            }
            MII_RD(kEsd);         /* EVT WCHNET_ESDExceptionHandling */
            s_esd = s_rd ? (uint8_t)(s_esd + 1u) : (uint8_t)0u;
            if (s_missed >= CFG_ETH_PHY_MISS || s_esd > CFG_ETH_PHY_MISS) {
                s_esd = 0u;
                s_phyResets++;
                linkDown();
                MII_WR(kBcr, kBcrReset);
                s_lookMs = millis();
                s_waitMs = CFG_ETH_PHY_RESET_MS;
                STEP_UNTIL(true);
                MII_WR(kBcr, s_bcr);
            }
        }
    default:
        s_pc = 0u;
        break;
    }
}
#undef MII_RD
#undef MII_WR
#undef STEP_UNTIL

/* In RAM: an interrupt waits for a flash fetch, up to 2.5 us (HW-26 26.52). */
void phyTask()
{
    if (ETH->MACMIIAR & 1u) {   /* transfer still running */
        if (usSince(s_miiUs) > CFG_ETH_MII_TIMEOUT_US) {
            s_miiDead = true;
        }
        return;
    }
    if (!s_phyReady) {
        phyStart();
        return;
    }
    if (msSince(s_lookMs) >= s_waitMs) {
        s_waitMs = 0u;
        phyPoll();
    }
}

PA_COLD void step()   /* bring-up until the PHY answers */
{
    switch (s_st) {
    case St::Pll:
        if (!(RCC->CTLR & (1u << 27))) {
            return;
        }
        RCC->HBPCENR |= 1u << 14;
        ETH->MACPHYCR &= ~(1u << 30);   /* PHY power on */
        ETH->MACPHYCR |= 1u << 31;      /* PHY out of reset */
        ETH->DMABMR |= 1u;              /* MAC reset, clears itself */
        s_st = St::SoftRst;
        break;
    case St::SoftRst:
        if (ETH->DMABMR & 1u) {
            return;
        }
        macConfig();
        pinAlternate(PIN_ETH_LED0, 10u, GPIO_Mode_AF_PP, GPIO_Speed_High);
        pinAlternate(PIN_ETH_LED1, 10u, GPIO_Mode_AF_PP, GPIO_Speed_High);
        s_pc = 0u;
        s_st = St::Phy;
        break;
    case St::Phy:
        phyTask();
        if (s_phyReady) {
            s_st = St::Up;
        }
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------- what the stack and the services need */

/* What moved in a packed frame: the set voltage and the relays */
uint32_t moves(uint32_t first) { return Setpoints::startIn(first) | (uint32_t)(Relay::streamWord(first) | StreamCorr::kRiseTimed) << 16; }

/* The end of the display core's clip ring (v3f/main.cpp lendRing()). Taken only when it is still offered after ring_used
 * is out: the display core takes it back first and then waits for ring_used, so both never have it. */
uint8_t *loan(bool use)
{
    if (g_mailbox.disp.magic != CFG_MBOX_MAGIC) {
        return nullptr;
    }
    const uint32_t want = use ? 1u : 0u;
    if (g_mailbox.live.ring_used != want) {
        mboxFence();   /* the last byte is out before the ring is given back */
        g_mailbox.live.ring_used = want;
        mboxFence();
    }
    return reinterpret_cast<uint8_t *>((uintptr_t)g_mailbox.disp.net_ring);
}

/* The stream's waiting line (net/Spill): RAM and card of the display core (v3f/SdSpill), by the same turn rule */
SharedSpill *spill()
{
    const SharedDisp &d = g_mailbox.disp;
    return d.magic == CFG_MBOX_MAGIC && d.sd_io != 0u ? reinterpret_cast<SharedSpill *>((uintptr_t)reinterpret_cast<const SharedSdIo *>((uintptr_t)d.sd_io)->spill) : nullptr;
}
uint8_t *spillRam(bool use)
{
    SharedSpill *const x = spill();
    if (x == nullptr) {
        return nullptr;
    }
    const uint32_t want = use ? 1u : 0u;
    if (x->used != want) {
        mboxFence();
        x->used = want;
        mboxFence();
    }
    return reinterpret_cast<uint8_t *>((uintptr_t)x->ram);
}
uint32_t spillSlots() { return spill()->slots; }
bool spillStart(bool write, uint32_t slot, uint32_t n, uint8_t *buf)
{
    SharedSpill &x = *spill();
    x.write = write ? 1u : 0u;
    x.slot  = slot;
    x.n     = n;
    x.buf   = (uint32_t)(uintptr_t)buf;
    mboxFence();
    x.seq = x.seq + 1u;
    return true;
}
uint8_t spillDone()
{
    const SharedSpill &x = *spill();
    return x.ack != x.seq ? (uint8_t)0u : x.ok != 0u ? (uint8_t)1u : (uint8_t)2u;
}

void view(Services::View &v)
{
    Acq::View a;
    Acq::view(a);
    v = {a.run, a.from, a.done, a.dma, a.drops, a.range, a.lag, a.on};
}

PA_COLD void makeId(Net::Id &id)
{
    static PA_COLD_DATA const char kHex[] = "0123456789abcdef";
    macAddr(id.mac);
    strcpy(s_host, "poweranalyzer-");
    strcpy(s_inst, "PowerAnalyzer ");
    const size_t h = strlen(s_host), i = strlen(s_inst);
    for (uint8_t k = 0; k < 4u; k++) {
        const char c  = kHex[(id.mac[4u + k / 2u] >> (k & 1u ? 0u : 4u)) & 15u];
        s_host[h + k] = c;
        s_inst[i + k] = (char)(c >= 'a' ? c - 32 : c);
    }
    s_host[h + 4u] = s_inst[i + 4u] = '\0';
    uint32_t u[3];
    Hal::uid(u);
    Fmt::format(s_txtSer, sizeof(s_txtSer), "SerialNumber=%08lX%08lX", (unsigned long)u[1], (unsigned long)u[0]);
    Fmt::format(s_txtFw, sizeof(s_txtFw), "FirmwareVersion=%s", Board::kFwVersion);
    s_txt[0]    = "txtvers=1";
    s_txt[1]    = "Manufacturer=PowerAnalyzer";
    s_txt[2]    = "Model=PowerAnalyzer SMU";
    s_txt[3]    = s_txtSer;
    s_txt[4]    = s_txtFw;
    id.host     = s_host;
    id.instance = s_inst;
    id.txt      = s_txt;
    id.txtN     = 5u;
    id.svc      = Services::kServices;
    id.svcN     = Services::kServiceCount;
    s_rng       = u[0] ^ (u[1] << 7) ^ u[2];
}

PA_COLD void applyIp()
{
    const Settings::Data &d = Settings::get();
    Net::setStatic(d.ip, d.mask);
    s_ipSet = true;
}

PA_COLD void stopped()   /* a dead MDIO bus or a DMA bus error: the unit goes on without Ethernet */
{
    Fault::raise(FAULT_ETH, s_miiDead ? 1u : 2u, faultRuntimeSeverity(FAULT_ETH));
    linkDown();
    s_st = St::Dead;
}

uint32_t s_newMs;     /* setNet(): when */
bool     s_newIp;

void slowTask()
{
    if (!s_ipSet && Settings::done()) {
        applyIp();
    }
    if (s_newIp && msSince(s_newMs) >= CFG_LAN_APPLY_MS) {
        s_newIp = false;
        applyIp();
    }
    phyTask();
}

/* ---------------------------------------------------------------- console */

PA_COLD bool parseIp(const char *s, uint32_t &out)
{
    uint32_t v = 0u;
    for (uint8_t i = 0; i < 4u; i++) {
        char               *e = nullptr;
        const unsigned long n = strtoul(s, &e, 10);
        if (e == s || n > 255u || *e != (i < 3u ? '.' : '\0')) {
            return false;
        }
        v = (v << 8) | (uint32_t)n;
        s = e + 1;
    }
    out = v;
    return true;
}

PA_COLD void cmdEth(uint8_t argc, char **argv)
{
    static PA_COLD_DATA const char *const kKind[] = {"none", "DHCP", "link-local", "fixed"};
    if (argc >= 2) {
        uint32_t   ip = 0u, mask = 0xFFFFFF00u;
        const bool dhcp = argc >= 3 && strcmp(argv[2], "dhcp") == 0;
        if (strcmp(argv[1], "ip") != 0 || argc < 3 ||
            !(dhcp || (parseIp(argv[2], ip) && ip != 0u && (argc < 4 || parseIp(argv[3], mask))))) {
            Debug::print("  usage: eth [ip dhcp | ip <address> [mask]]\r\n");
            return;
        }
        if (!Settings::setNet(ip, dhcp ? 0u : mask)) {
            Debug::print("  settings busy, try again\r\n");
            return;
        }
        applyIp();
    }
    if (s_st != St::Up) {
        Debug::print("  ethernet off\r\n");
        return;
    }
    uint8_t m[6];
    macAddr(m);
    const uint32_t ip = Net::ip();
    Debug::printf("  link %s%s, address %lu.%lu.%lu.%lu (%s), %s.local\r\n", s_link ? (s_100 ? "100M" : "10M") : "down",
                  s_link ? (s_full ? " full duplex" : " half duplex") : "", (unsigned long)(ip >> 24),
                  (unsigned long)(ip >> 16 & 255u), (unsigned long)(ip >> 8 & 255u), (unsigned long)(ip & 255u),
                  kKind[(uint8_t)Net::addrKind()], s_host);
    Debug::printf("  MAC %02X:%02X:%02X:%02X:%02X:%02X, SCPI clients %u, stream %s\r\n", m[0], m[1], m[2], m[3], m[4], m[5],
                  (unsigned)Services::scpiClients(), Services::streaming() ? "on" : "off");
    const Net::Stats      &n = Net::stats();
    const Services::Stats &v = Services::stats();
    Debug::printf("  frames in %lu, out %lu, bad %lu, errors %lu\r\n", (unsigned long)n.rx, (unsigned long)n.tx,
                  (unsigned long)n.rxBad, (unsigned long)s_rxErr);
    const uint32_t gone = ETH->DMAMFBOCR;   /* reading clears it. RM 31: dropped with the ring full, and in the MAC's own FIFO */
    s_rxLost += (gone & 0xFFFFu) + ((gone >> 17) & 0x7FFu);
    {
        FrameTurn f;
        {
            Quiet q;
            f = s_turn;
        }
        const bool any = f.lo != INT32_MAX;
        Debug::printf("  frames sent %lu, end after the reckoned one %ld to %ld us: <0 %lu, 0-1 %lu, 2-3 %lu, 4-7 %lu, 8-15 %lu, 16-63 %lu, more %lu\r\n", (unsigned long)f.ends,
                      (long)(any ? f.lo : 0), (long)(any ? f.hi : 0), (unsigned long)f.bin[0], (unsigned long)f.bin[1], (unsigned long)f.bin[2], (unsigned long)f.bin[3],
                      (unsigned long)f.bin[4], (unsigned long)f.bin[5], (unsigned long)f.bin[6]);
        Debug::printf("  end interrupt: %lu stray, %lu asked again; kicked again %lu\r\n", (unsigned long)s_txN.stray, (unsigned long)s_txN.again, (unsigned long)s_txN.rekick);
    }
    Debug::printf("  receive ring full %lu times, frames dropped there %lu\r\n", (unsigned long)s_rxFull, (unsigned long)s_rxLost);
    Debug::printf("  resent %lu slow (%lu needless, the ACK was late), %lu fast; refused %lu, resets %lu; links %lu, PHY resets %lu\r\n", (unsigned long)n.rto, (unsigned long)n.late,
                  (unsigned long)n.fast, (unsigned long)n.refused, (unsigned long)n.resets, (unsigned long)s_links,
                  (unsigned long)s_phyResets);
    Debug::printf("  stream %lu frames, %lu samples, lost %lu\r\n", (unsigned long)v.frames, (unsigned long)v.samples,
                  (unsigned long)v.lost);
    Debug::printf("  frames lost: PC not reading %lu, no ACK %lu, loop late %lu, ring overrun %lu; sent plain to catch up %lu\r\n", (unsigned long)v.why[0],
                  (unsigned long)v.why[1], (unsigned long)v.why[2], (unsigned long)v.why[3], (unsigned long)v.plain);
    const Spill::Stats &w = Spill::stats();
    if (w.times != 0u) {
        const SharedSpill *const x = spill();
        Debug::printf("  waiting line: used %lu times, %lu bytes at most, %lu now; card %lu written in %lu commands, %lu of them paused, %lu ms in all, %lu read, longest %lu us, %lu failed, %lu places, %lu streams ended\r\n",
                      (unsigned long)w.times, (unsigned long)w.most, (unsigned long)Spill::waiting(), (unsigned long)w.writes, (unsigned long)w.ops, (unsigned long)w.pauses, (unsigned long)w.pauseMs, (unsigned long)w.reads,
                      (unsigned long)w.worstUs, (unsigned long)w.fails, (unsigned long)(x != nullptr ? x->slots : 0u), (unsigned long)w.broken);
        if (w.full.n + w.away != 0u) {
            Debug::printf("  line not to be had at %lu frames, full at %lu; last: %lu bytes waited, %u of %u buffers free, card %s for %lu us\r\n", (unsigned long)w.away, (unsigned long)w.full.n, (unsigned long)w.full.waits,
                          (unsigned)w.full.free, (unsigned)CFG_SPILL_BUFS, w.full.op == 0u ? "idle" : w.full.op == 1u ? "writing" : "reading", (unsigned long)w.full.opUs);
        }
    }
    if (v.late.ms != 0u) {
        Debug::printf("  last late, %lu ms ago: pass %lu us, %lu samples not sent, %lu of them read, room %lu\r\n", (unsigned long)(millis() - v.late.ms),
                      (unsigned long)v.late.gapUs, (unsigned long)v.late.measured, (unsigned long)v.late.read, (unsigned long)v.late.room);
    }
    Debug::printf("  longest wait for an ACK since the last 'eth' %lu ms. At a frame lost: ACK %lu ms, any packet %lu ms\r\n",
                  (unsigned long)Net::quietTake(), (unsigned long)v.ackMs, (unsigned long)v.anyMs);
    const Net::SendState &x = v.at;
    if (x.ring != 0u) {
        Debug::printf("  then, %lu ms: ring %lu, queued %lu, out %lu, cwnd %lu, timeouts %lu\r\n", (unsigned long)x.ms, (unsigned long)x.ring, (unsigned long)x.queued, (unsigned long)x.out, (unsigned long)x.cwnd, (unsigned long)x.rto);
    }
}

}  // namespace

extern "C" void ETH_IRQHandler(void) PA_IRQ;
extern "C" void ETH_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kEth);
    const bool sent = (ETH->DMASR & ETH_DMASR_TS) != 0u;
    ETH->DMASR = ETH_DMASR_TS | ETH_DMASR_NIS;   /* before the look: an end after it asks again */
    (void)ETH->DMASR;                            /* the write is through before the return, else the same request comes twice */
    const uint32_t n = txEnds();
    if (sent || s_again != 0u) {
        s_strayRow = 0u;
    } else {
        s_txN.stray++;
        if (++s_strayRow >= 1000u) {   /* in a row, and nothing here clears it: the main loop sees the ends then */
            NVIC_DisableIRQ(ETH_IRQn);
            return;
        }
    }
    txGive();
    /* the end is told before the descriptor is written back, or the DMA does not rest yet: a moment later */
    const bool early = (sent && n == 0u && s_turn.out != 0u) || (s_txWait != 0u && s_turn.out == 0u && !Spi2::inSlot());
    if (early && s_again < CFG_ETH_AGAIN) {
        s_again++;
        s_txN.again++;
        NVIC_SetPendingIRQ(ETH_IRQn);
    } else {
        s_again = 0u;
    }
}

namespace Eth {

bool writeMayStart()
{
    if (!s_link) {
        return true;
    }
    (void)txEnds();
    /* 10 Mbit/s: a frame takes 1.2 ms, too long to wait for */
    const FrameTurn::Rule r = DacSlot::besideFrames() || !s_100 ? FrameTurn::Rule::Clock : FrameTurn::Rule::Rest;
    return s_turn.writeMayStart(r, micros, txState());
}

void writeOver()
{
    (void)txEnds();
    txGive();
}

PA_COLD void clearTurns()
{
    Quiet q;
    s_turn.clearCounts();
    s_txN = {};
}

PA_COLD Ladder::Status begin()
{
    Net::Id id{};
    makeId(id);
    Net::begin({txBuf, txSend, Hal::millis, rnd, CFG_ETH_HW_CSUM != 0u}, id);
    Services::begin({view, Acq::codeRing(), Acq::flagRing(), Hal::millis, Hal::micros, Console::exec, CapModel::streamCorr, loan, Logic::stream, moves, {spillRam, spillSlots, spillStart, spillDone}});
    Hal::dbgTee(1u, Services::text);
    RCC->CTLR |= 1u << 26;   /* Ethernet PLL; ready seen in step() */
    s_st = St::Pll;
    return Ladder::WAIT;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    static PA_COLD_DATA const char *const kStage[] = {"off", "PLL not locked", "MAC in reset", "PHY silent", "up", "stopped"};
    if (s_st != St::Up) {
        step();
        Fmt::format(detail, n, "%s", kStage[(uint8_t)s_st]);
        return s_st == St::Dead || s_st == St::Off ? Ladder::FAIL : Ladder::WAIT;
    }
    Fmt::format(detail, n, "PHY answers, %s", s_link ? "link up" : "no link yet");
    return Ladder::OK;
}

bool linkUp() { return s_link; }

PA_COLD void linkInfo(bool &up, bool &fast, bool &full)
{
    up   = s_link;
    fast = s_100;
    full = s_full;
}

PA_COLD bool dhcp() { return Settings::get().ip == 0u; }

PA_COLD void fixed(uint32_t &ip, uint32_t &mask)
{
    ip   = dhcp() ? Net::ip() : Settings::get().ip;
    mask = dhcp() ? Net::mask() : Settings::get().mask;
}

PA_COLD bool setNet(uint32_t ip, uint32_t mask)
{
    if (!Settings::setNet(ip, ip == 0u ? 0u : mask)) {
        return false;
    }
    s_newMs = millis();
    s_newIp = true;
    return true;
}

/* Every main-loop pass. The frame path is in ITCM; the PHY sequence is flash code, one MDIO transfer at a time. */
void task()
{
    if (s_st != St::Up) {
        return;
    }
    uint32_t t = micros();
    {
        Quiet q;   /* what no interrupt saw */
        (void)txEnds();
        txGive();
        if (s_turn.out != 0u && !Spi2::inSlot() && FrameTurn::rests(txState()) && micros() - s_turn.startUs > CFG_ETH_REKICK_US) {
            s_txN.rekick++;
            kick();
        }
    }
    if (s_link) {
        rxTask();
    }
    if (s_link || Net::usbUp()) {   /* the USB cable is a network too: board/Usb */
        Services::part(0u, t);
        Services::task();
        t = micros();
    }
    Net::task();
    Services::part(6u, t);
    if (s_miiDead || (ETH->DMASR & ETH_DMASR_FBES)) {
        stopped();
        return;
    }
    static uint32_t s_last;
    const uint32_t  now = millis();
    if (s_last != now) {   /* one PHY step a millisecond */
        s_last = now;
        slowTask();
        Services::part(7u, t);
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"eth", "eth [ip dhcp | ip <address> [mask]]: Ethernet", cmdEth},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Eth
