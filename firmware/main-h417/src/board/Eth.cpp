/*
 * board/Eth.cpp - see Eth.h.
 */
#include "board/Eth.h"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/Settings.h"
#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"
#include "net/Net.h"
#include "net/Services.h"
#include "pa_cold.h"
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
constexpr uint32_t kTxLs = 0x20000000u, kTxFs = 0x10000000u, kTxCic = 0x00C00000u, kTxTch = 0x00100000u;
constexpr uint32_t kRxEs = 0x8000u, kRxFs = 0x200u, kRxLs = 0x100u, kRxRch = 0x4000u;

static_assert(CFG_ETH_BUF_BYTES % 32u == 0u && CFG_ETH_BUF_BYTES >= Net::kFrameMax + 4u, "frame and CRC, DMA alignment");

Desc     s_txD[CFG_ETH_TX_BUFS] __attribute__((aligned(32)));
Desc     s_rxD[CFG_ETH_RX_BUFS] __attribute__((aligned(32)));
uint8_t  s_ethTx[CFG_ETH_TX_BUFS][CFG_ETH_BUF_BYTES] __attribute__((aligned(32)));
uint8_t  s_ethRx[CFG_ETH_RX_BUFS][CFG_ETH_BUF_BYTES] __attribute__((aligned(32)));
uint32_t s_txI, s_rxI, s_rxErr;

inline void barrier() { __asm volatile("fence rw, rw"); }   /* the DMA sees the data before the OWN bit */

uint8_t *txBuf()
{
    return s_txD[s_txI].status & kOwn ? nullptr : s_ethTx[s_txI];
}

void txSend(uint16_t len)
{
    Desc &d = s_txD[s_txI];
    d.ctrl  = len;
    barrier();
    d.status = kOwn | kTxLs | kTxFs | kTxTch | (CFG_ETH_HW_CSUM ? kTxCic : 0u);
    barrier();
    ETH->DMASR   = ETH_DMASR_TBUS;
    ETH->DMATPDR = 0u;
    s_txI        = (s_txI + 1u) % CFG_ETH_TX_BUFS;
}

void rxTask()
{
    for (uint8_t k = 0; k < CFG_ETH_RX_BUFS; k++) {
        Desc          &d  = s_rxD[s_rxI];
        const uint32_t st = d.status;
        if (st & kOwn) {
            break;
        }
        barrier();
        const uint32_t n = (st >> 16) & 0x3FFFu;   /* with the CRC */
        if ((st & (kRxEs | kRxFs | kRxLs)) == (kRxFs | kRxLs) && n > 18u && n <= CFG_ETH_BUF_BYTES) {
            Net::input(s_ethRx[s_rxI], (uint16_t)(n - 4u));
        } else {
            s_rxErr++;
        }
        d.status = kOwn;
        s_rxI    = (s_rxI + 1u) % CFG_ETH_RX_BUFS;
    }
    if (ETH->DMASR & ETH_DMASR_RBUS) {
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
        s_rxD[i].ctrl   = kRxRch | CFG_ETH_BUF_BYTES;
        s_rxD[i].buf    = (uint32_t)s_ethRx[i];
        s_rxD[i].next   = (uint32_t)&s_rxD[(i + 1u) % CFG_ETH_RX_BUFS];
        s_rxD[i].status = kOwn;
    }
    s_txI = s_rxI = 0u;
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
uint16_t    s_pc;                  /* where the PHY sequence goes on */
uint16_t    s_rd;                  /* last value read */
uint16_t    s_bcr, s_bsr;
uint8_t     s_missed, s_esd;
bool        s_phyReady, s_link, s_valid, s_pnWait, s_full, s_100, s_ipSet, s_miiDead;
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
    ETH->MMCTIMR   = ETH_MMCTIMR_TGFM;
    ETH->MMCRIMR   = ETH_MMCRIMR_RGUFM | ETH_MMCRIMR_RFCEM;
    ETH->DMAIER    = 0u;   /* polled */
    descInit();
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

/* In RAM: it runs on every pass, and an interrupt waits for a flash fetch, up to 2.5 us (HW-26 26.52). */
void phyTask()
{
    if (ETH->MACMIIAR & 1u) {   /* transfer still running */
        if ((uint32_t)(micros() - s_miiUs) > CFG_ETH_MII_TIMEOUT_US) {
            s_miiDead = true;
        }
        return;
    }
    switch (s_pc) {
    case 0:
        MII_RD(kBcr);
        MII_WR(kBcr, s_rd | kBcrReset);
        s_lookMs = millis();
        STEP_UNTIL((uint32_t)(millis() - s_lookMs) >= 2u);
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
        for (;;) {   /* every step leaves by return */
            s_lookMs = millis();
            STEP_UNTIL((uint32_t)(millis() - s_lookMs) >= CFG_ETH_POLL_MS);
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
                } else if ((uint32_t)(millis() - s_pnMs) >= CFG_ETH_PN_MS) {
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
                STEP_UNTIL((uint32_t)(millis() - s_lookMs) >= 2u);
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

void view(Services::View &v)
{
    Acq::View a;
    Acq::view(a);
    v = {a.run, a.from, a.done, a.dma, a.drops, a.range, a.lag, a.on};
}

PA_COLD void makeId(Net::Id &id)
{
    static const char kHex[] = "0123456789abcdef";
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

void slowTask()
{
    if (!s_ipSet && Settings::done()) {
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
    static const char *const kKind[] = {"none", "DHCP", "link-local", "fixed"};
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
    Debug::printf("  resent %lu slow, %lu fast; refused %lu, resets %lu; links %lu, PHY resets %lu\r\n", (unsigned long)n.rto,
                  (unsigned long)n.fast, (unsigned long)n.refused, (unsigned long)n.resets, (unsigned long)s_links,
                  (unsigned long)s_phyResets);
    Debug::printf("  stream %lu frames, %lu samples, lost %lu\r\n", (unsigned long)v.frames, (unsigned long)v.samples,
                  (unsigned long)v.lost);
}

}  // namespace

namespace Eth {

PA_COLD Ladder::Status begin()
{
    Net::Id id{};
    makeId(id);
    Net::begin({txBuf, txSend, Hal::millis, rnd, CFG_ETH_HW_CSUM != 0u}, id);
    Services::begin({view, Acq::codeRing(), Acq::flagRing(), Hal::millis, Hal::micros, Console::exec});
    Hal::dbgTee(1u, Services::text);
    RCC->CTLR |= 1u << 26;   /* Ethernet PLL; ready seen in step() */
    s_st = St::Pll;
    return Ladder::WAIT;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    static const char *const kStage[] = {"off", "PLL not locked", "MAC in reset", "PHY silent", "up", "stopped"};
    if (s_st != St::Up) {
        step();
        Fmt::format(detail, n, "%s", kStage[(uint8_t)s_st]);
        return s_st == St::Dead || s_st == St::Off ? Ladder::FAIL : Ladder::WAIT;
    }
    Fmt::format(detail, n, "PHY answers, %s", s_link ? "link up" : "no link yet");
    return Ladder::OK;
}

bool linkUp() { return s_link; }

/* Every main-loop pass. The frame path is in ITCM; the PHY sequence is flash code, one MDIO transfer at a time. */
void task()
{
    if (s_st != St::Up) {
        return;
    }
    if (s_link) {
        rxTask();
        Services::task();
    }
    Net::task();
    if (s_miiDead || (ETH->DMASR & ETH_DMASR_FBES)) {
        stopped();
        return;
    }
    static uint32_t s_last;
    const uint32_t  now = millis();
    if (s_last != now) {   /* one PHY step a millisecond */
        s_last = now;
        slowTask();
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"eth", "eth [ip dhcp | ip <address> [mask]]: Ethernet", cmdEth},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Eth
