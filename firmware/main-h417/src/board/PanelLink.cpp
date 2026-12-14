#include "board/PanelLink.h"

#include <stdlib.h>
#include <string.h>

#include "pa_cold.h"
#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma2_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"

#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"

static_assert((CFG_PANEL_RX_RING & (CFG_PANEL_RX_RING - 1u)) == 0u, "RX ring must be a power of 2");
static_assert(CFG_UART_BAUD_OK(CFG_PANEL_BAUD), "panel baud: BRR or error out of range at this HCLK");

namespace {

constexpr uint8_t kSof     = 0xA5u;
constexpr uint8_t kRxCh    = CFG_DMA2_PANEL_RX_CH;
constexpr uint8_t kTxCh    = CFG_DMA2_PANEL_TX_CH;
constexpr uint8_t kRingMsk = (uint8_t)(CFG_PANEL_RX_RING - 1u);

/* H417 to panel */
enum : uint8_t { THello = 1, TLed = 2, TBl = 3, TRtcSet = 4, TRtcGet = 5, TState = 6, TPing = 7 };
/* panel to H417 */
enum : uint8_t { PHello = 0x81, PKey = 0x82, PEnc = 0x83, PPower = 0x84, PRtc = 0x85, PPong = 0x87 };
/* what is waiting to be sent, in this order */
enum : uint8_t { WLed = 1, WBl = 2, WRtcSet = 4, WRtcGet = 8, WState = 16 };

enum class Link : uint8_t { Down, Hello, Up };

uint8_t           s_rx[CFG_PANEL_RX_RING];
uint8_t           s_rd;                 /* ring read index */
uint8_t           s_tx[CFG_PANEL_PAYLOAD_MAX + 4u];
bool              s_txBusy;
volatile bool     s_idle;               /* idle-line interrupt: a frame just ended */
volatile uint32_t s_uartErr;            /* framing, noise, overrun, counted by the interrupt */
uint32_t          s_pendAt;             /* when unparsed bytes were first seen */
uint32_t          s_partialAt;
bool              s_open;

Link     s_link;
bool     s_wasUp;                       /* the link was up once: a loss is a fault */
uint32_t s_lastRx, s_helloAt, s_pingAt, s_upAt;
uint8_t  s_pend;
uint8_t  s_state = 1u;                  /* TState value: 1 good, 2 going down, 3 fault */
uint8_t  s_led[CFG_PANEL_LEDS];         /* mode << 4 | colour */
uint8_t  s_bl;
bool     s_blSet, s_ledSet;             /* sent again to a panel that restarted, only once the PC or console set them */
uint32_t s_setEpoch;
uint8_t  s_loop;                        /* 'panel loop': frames still to send as the panel (PA2 jumpered to PA3) */

struct Info {
    uint8_t ver, fwMaj, fwMin, flags;
} s_info;

uint32_t s_epoch, s_epochMs;
bool     s_epochOk;

uint32_t s_nRx, s_nBad, s_nTx, s_nKey;
uint8_t  s_lastKind, s_lastId;
int8_t   s_lastVal;

PA_COLD uint16_t crc16(const uint8_t *p, uint32_t n, uint16_t c = 0xFFFFu)   /* CCITT, poly 0x1021, init 0xFFFF */
{
    for (uint32_t i = 0; i < n; i++) {
        c ^= (uint16_t)((uint16_t)p[i] << 8);
        for (uint8_t b = 0; b < 8u; b++) {
            c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1);
        }
    }
    return c;
}

PA_COLD void setLink(Link l)
{
    s_link              = l;
    g_mailbox.keys.link = (uint8_t)l;
}

PA_COLD void push(uint8_t kind, uint8_t id, int8_t val)
{
    SharedKeys &k = g_mailbox.keys;
    k.ev[k.wr & 7u] = Mbox::keyPack(kind, id, val);
    mboxFence();
    k.wr = (uint8_t)(k.wr + 1u);   /* V3F reads the event only after the count moved */
    s_nKey++;
    s_lastKind = kind;
    s_lastId   = id;
    s_lastVal  = val;
}

PA_COLD void gotFrame(uint8_t type, const uint8_t *p, uint8_t n, uint32_t now)
{
    if (type != PHello && s_link != Link::Up) {
        return;   /* events only from a panel that said HELLO */
    }
    switch (type) {
    case PHello:
        if (n >= 4u) {
            s_info = {p[0], p[1], p[2], p[3]};
            s_upAt = now;
            s_pend |= (uint8_t)(WState | WRtcGet | (s_ledSet ? WLed : 0) | (s_blSet ? WBl : 0));   /* a panel that restarted gets our state again */
            if (s_link != Link::Up) {
                Debug::printf("  panel up: link v%u, fw %u.%u\r\n", (unsigned)p[0], (unsigned)p[1], (unsigned)p[2]);
            }
            setLink(Link::Up);
            s_wasUp = true;
            Fault::clear(FAULT_PANEL);
        }
        break;
    case PKey:
        if (n >= 2u && p[1] >= Mbox::kKeyDown && p[1] <= Mbox::kKeyRepeat) {
            push(p[1], p[0], 0);
        }
        break;
    case PEnc:
        if (n >= 1u) {
            push(Mbox::kEnc, 0u, (int8_t)p[0]);
        }
        break;
    case PPower:
        if (n >= 1u) {
            push(Mbox::kPower, 0u, (int8_t)p[0]);
        }
        break;
    case PRtc:
        if (n >= 5u && p[0] != 0u) {
            s_epoch   = (uint32_t)p[1] | ((uint32_t)p[2] << 8) | ((uint32_t)p[3] << 16) | ((uint32_t)p[4] << 24);
            s_epochMs = now;
            s_epochOk = true;
        }
        break;
    default:
        break;   /* PONG and unknown types: the frame itself proves the link */
    }
}

/* One pass over the ring: every complete frame is handled. Resync by dropping one byte at a time. */
PA_COLD void parse(uint32_t now)
{
    const uint8_t wr = (uint8_t)(CFG_PANEL_RX_RING - Dma2::ch(kRxCh)->CNTR);
    for (;;) {
        const uint8_t have = (uint8_t)(wr - s_rd);
        if (have == 0u) {
            s_partialAt = 0u;
            return;
        }
        if (s_rx[s_rd] != kSof) {
            s_rd++;
            continue;
        }
        if (have < 2u) {
            break;
        }
        const uint8_t len = s_rx[(uint8_t)(s_rd + 1u)];   /* type + payload */
        if (len < 1u || len > CFG_PANEL_PAYLOAD_MAX) {
            s_nBad++;
            s_rd++;
            continue;
        }
        if (have < (uint8_t)(len + 4u)) {
            break;   /* not all here yet */
        }
        uint8_t f[CFG_PANEL_PAYLOAD_MAX + 1u];   /* len, type, payload */
        for (uint8_t i = 0; i <= len; i++) {
            f[i] = s_rx[(uint8_t)(s_rd + 1u + i)];
        }
        const uint16_t got = (uint16_t)(s_rx[(uint8_t)(s_rd + 2u + len)] | ((uint16_t)s_rx[(uint8_t)(s_rd + 3u + len)] << 8));
        if (crc16(f, (uint32_t)len + 1u) != got) {
            s_nBad++;
            s_rd++;
            continue;
        }
        s_rd = (uint8_t)(s_rd + len + 4u);
        s_nRx++;
        s_lastRx = now;
        gotFrame(f[1], &f[2], (uint8_t)(len - 1u), now);
    }
    /* a frame is half there */
    if (s_partialAt == 0u) {
        s_partialAt = now | 1u;
    } else if (now - s_partialAt > CFG_PANEL_PARTIAL_MS) {
        s_partialAt = 0u;
        s_nBad++;
        s_rd++;
    }
}

bool txIdle()
{
    if (s_txBusy && (DMA2->INTFR & Dma2::tcif(kTxCh)) != 0u) {
        DMA2->INTFCR = Dma2::all(kTxCh);
        s_txBusy     = false;
    }
    return !s_txBusy;
}

PA_COLD void send(uint8_t type, const uint8_t *p, uint8_t n)
{
    s_tx[0] = kSof;
    s_tx[1] = (uint8_t)(n + 1u);
    s_tx[2] = type;
    for (uint8_t i = 0; i < n; i++) {
        s_tx[3u + i] = p[i];
    }
    const uint16_t c = crc16(&s_tx[1], (uint32_t)n + 2u);
    s_tx[3u + n]     = (uint8_t)c;
    s_tx[4u + n]     = (uint8_t)(c >> 8);
    s_txBusy         = true;
    s_nTx++;
    Dma2::go(kTxCh, s_tx, (uint16_t)(n + 5u));
}

void schedule(uint32_t now)
{
    if (!txIdle()) {
        return;
    }
    if (s_loop != 0u) {   /* bench loopback: this side plays the panel */
        static const uint8_t kHello[4] = {CFG_PANEL_VER, 1u, 0u, 1u}, kKey[2] = {3u, Mbox::kKeyDown}, kEnc[1] = {2u};
        const uint8_t        step      = s_loop--;
        if (step == 3u) {
            send(PHello, kHello, 4u);
        } else if (step == 2u) {
            send(PKey, kKey, 2u);
        } else {
            send(PEnc, kEnc, 1u);
        }
        return;
    }
    if (s_link != Link::Up) {
        if (now - s_helloAt >= CFG_PANEL_HELLO_MS) {
            s_helloAt       = now;
            const uint8_t h[2] = {CFG_PANEL_VER, 0u};
            send(THello, h, 2u);
            if (s_link == Link::Down) {
                setLink(Link::Hello);
            }
        }
        return;
    }
    if (s_pend & WLed) {
        s_pend &= (uint8_t)~WLed;
        uint8_t b[CFG_PANEL_LEDS + 2u] = {0u, CFG_PANEL_LEDS};
        memcpy(&b[2], s_led, CFG_PANEL_LEDS);
        send(TLed, b, (uint8_t)(CFG_PANEL_LEDS + 2u));
    } else if (s_pend & WBl) {
        s_pend &= (uint8_t)~WBl;
        send(TBl, &s_bl, 1u);
    } else if (s_pend & WRtcSet) {
        s_pend &= (uint8_t)~WRtcSet;
        const uint8_t b[4] = {(uint8_t)s_setEpoch, (uint8_t)(s_setEpoch >> 8), (uint8_t)(s_setEpoch >> 16),
                              (uint8_t)(s_setEpoch >> 24)};
        send(TRtcSet, b, 4u);
        s_pend |= WRtcGet;   /* read it back */
    } else if (s_pend & WRtcGet) {
        s_pend &= (uint8_t)~WRtcGet;
        send(TRtcGet, nullptr, 0u);
    } else if (s_pend & WState) {
        s_pend &= (uint8_t)~WState;
        send(TState, &s_state, 1u);
    } else if (now - s_pingAt >= CFG_PANEL_PING_MS) {
        s_pingAt = now;
        send(TPing, nullptr, 0u);
    }
}

/* Unix seconds to date and time (days from civil, H. Hinnant). */
PA_COLD void civil(uint32_t t, char *out, size_t n)
{
    const uint32_t days = t / 86400u, sec = t % 86400u;
    const int32_t  z    = (int32_t)days + 719468;
    const int32_t  era  = z / 146097;
    const uint32_t doe  = (uint32_t)(z - era * 146097);
    const uint32_t yoe  = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const uint32_t doy  = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const uint32_t mp   = (5u * doy + 2u) / 153u;
    const uint32_t d    = doy - (153u * mp + 2u) / 5u + 1u;
    const uint32_t m    = mp < 10u ? mp + 3u : mp - 9u;
    const uint32_t y    = yoe + (uint32_t)era * 400u + (m <= 2u ? 1u : 0u);
    Fmt::format(out, n, "%04u-%02u-%02u %02u:%02u:%02u", (unsigned)y, (unsigned)m, (unsigned)d, (unsigned)(sec / 3600u),
                (unsigned)(sec / 60u % 60u), (unsigned)(sec % 60u));
}

PA_COLD bool num(const char *s, unsigned long max, unsigned long &v)
{
    char *end = nullptr;
    v         = strtoul(s, &end, 0);
    return end != s && *end == '\0' && v <= max;
}

PA_COLD void cmdPanel(uint8_t argc, char **argv)
{
    unsigned long a = 0u, b = 0u, c = 0u;
    if (argc >= 2u && strcmp(argv[1], "led") == 0) {   /* led <0-24> <mode 0-4> <colour 0-15> */
        if (argc == 5u && num(argv[2], CFG_PANEL_LEDS - 1u, a) && num(argv[3], 4u, b) && num(argv[4], 15u, c)) {
            PanelLink::setLed((uint8_t)a, (uint8_t)b, (uint8_t)c);
            return;
        }
        Debug::printf("  panel led <0-24> <mode 0-4> <colour 0-15>\r\n");
        return;
    }
    if (argc == 2u && strcmp(argv[1], "loop") == 0) {   /* PA2 jumpered to PA3: HELLO, key 3 down, encoder +2 */
        s_loop = 3u;
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "bl") == 0) {
        if (argc == 3u && num(argv[2], 100u, a)) {
            PanelLink::setBacklight((uint8_t)a);
            return;
        }
        Debug::printf("  panel bl <0-100>\r\n");
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "rtc") == 0) {
        if (argc == 4u && strcmp(argv[2], "set") == 0 && num(argv[3], 0xFFFFFFFFul, a)) {
            PanelLink::setEpoch((uint32_t)a);
            return;
        }
        uint32_t e;
        if (!PanelLink::epochNow(e)) {
            Debug::printf("  rtc: never synced\r\n");
            return;
        }
        char t[24];
        civil(e, t, sizeof(t));
        Debug::printf("  rtc %lu  %s UTC\r\n", (unsigned long)e, t);
        return;
    }
    if (argc >= 2u) {
        Debug::printf("  panel [led|bl|rtc [set <unix s>]|loop]\r\n");
        return;
    }
    static const char *const kLink[] = {"down", "hello sent", "up"};
    Debug::printf("  link %s  panel v%u fw %u.%u flags %02x  up %lu ms ago\r\n", kLink[(uint8_t)s_link],
                  (unsigned)s_info.ver, (unsigned)s_info.fwMaj, (unsigned)s_info.fwMin, (unsigned)s_info.flags,
                  (unsigned long)(s_link == Link::Up ? millis() - s_upAt : 0u));
    Debug::printf("  rx %lu bad %lu uart %lu  tx %lu  keys %lu  last %u/%u/%d\r\n", (unsigned long)s_nRx,
                  (unsigned long)s_nBad, (unsigned long)s_uartErr, (unsigned long)s_nTx, (unsigned long)s_nKey,
                  (unsigned)s_lastKind, (unsigned)s_lastId, (int)s_lastVal);
}

}  // namespace

/* The idle-line interrupt: reading STATR then DATAR clears IDLE and the error flags. The line was idle, so the DMA
 * has taken the last byte already and the dummy DATAR read takes nothing. */
extern "C" void USART2_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void USART2_IRQHandler(void)
{
    const uint16_t st = USART2->STATR;
    (void)USART2->DATAR;
    if (st & (USART_STATR_PE | USART_STATR_FE | USART_STATR_NE | USART_STATR_ORE)) {
        s_uartErr = s_uartErr + 1u;
    }
    if (st & USART_STATR_IDLE) {
        s_idle = true;
    }
}

namespace PanelLink {

PA_COLD Ladder::Status begin()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART2, ENABLE);
    pinAlternate(PIN_TX_TO_DISPLAY, CFG_PANEL_AF, GPIO_Mode_AF_PP, GPIO_Speed_High);
    pinAlternate(PIN_RX_FROM_DISPLAY, CFG_PANEL_AF, GPIO_Mode_IN_FLOATING, GPIO_Speed_High);

    /* 8N1, TX + RX, registers as DbgUart (no SDK divider code): BRR = HCLK / baud, rounded. */
    USART2->CTLR2 = (uint16_t)(USART2->CTLR2 & ~USART_CTLR2_STOP);
    USART2->CTLR1 = (uint16_t)((USART2->CTLR1 & ~(USART_CTLR1_M | USART_CTLR1_PCE | USART_CTLR1_PS | USART_CTLR1_TE |
                                                  USART_CTLR1_RE)) | USART_CTLR1_TE | USART_CTLR1_RE);
    USART2->CTLR3 = (uint16_t)(USART2->CTLR3 & ~(USART_CTLR3_RTSE | USART_CTLR3_CTSE));
    USART2->BRR   = (uint16_t)((CFG_HCLK_HZ + CFG_PANEL_BAUD / 2u) / CFG_PANEL_BAUD);

    Dma2::setup(kTxCh, CFG_DMAREQ_USART2_TX, &USART2->DATAR, true, false, 1u, DMA_Priority_Low);
    Dma2::setup(kRxCh, CFG_DMAREQ_USART2_RX, &USART2->DATAR, false, true, 1u, DMA_Priority_Medium);
    s_rd = 0u;
    Dma2::go(kRxCh, s_rx, CFG_PANEL_RX_RING);

    USART2->CTLR3 |= USART_CTLR3_DMAT | USART_CTLR3_DMAR;
    USART2->CTLR1 |= USART_CTLR1_IDLEIE;
    USART2->CTLR1 |= USART_CTLR1_UE;
    NVIC_EnableIRQ(USART2_IRQn);

    s_open = true;
    setLink(Link::Down);
    s_lastRx = s_helloAt = millis();
    s_helloAt -= CFG_PANEL_HELLO_MS;   /* first HELLO on the first pass */
    return Ladder::OK;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    const bool on  = (USART2->CTLR1 & (USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE)) ==
                     (USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE);
    const bool dma = (Dma2::ch(kRxCh)->CFGR & DMA_CFGR1_EN) != 0u;
    if (!on || !dma) {
        Fmt::format(detail, n, "USART2 %s, RX DMA %s", on ? "on" : "OFF", dma ? "on" : "OFF");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "%lu baud, %s", (unsigned long)CFG_PANEL_BAUD,
                s_link == Link::Up ? "panel up" : "no panel yet");
    return Ladder::OK;
}

void task()   /* hot: every main-loop pass, with schedule() and txIdle() */
{
    if (!s_open) {
        return;
    }
    const uint32_t now = millis();
    const uint8_t  wr  = (uint8_t)(CFG_PANEL_RX_RING - Dma2::ch(kRxCh)->CNTR);
    if (wr != s_rd) {
        if (s_pendAt == 0u) {
            s_pendAt = now | 1u;
        }
        if (s_idle || now - s_pendAt >= CFG_PANEL_BATCH_MS) {
            s_idle   = false;
            s_pendAt = 0u;
            parse(now);
        }
    }
    schedule(now);
    if (s_link == Link::Up && now - s_lastRx > CFG_PANEL_LOST_MS) {
        setLink(Link::Down);
        Debug::printf("  panel link lost\r\n");
        if (s_wasUp) {
            Fault::raise(FAULT_PANEL, (uint16_t)((now - s_lastRx) / 1000u), faultRuntimeSeverity(FAULT_PANEL));
        }
    }
}

PA_COLD bool up() { return s_link == Link::Up; }

PA_COLD bool epochNow(uint32_t &epoch)
{
    if (!s_epochOk) {
        return false;
    }
    epoch = s_epoch + (millis() - s_epochMs) / 1000u;
    return true;
}

PA_COLD void setEpoch(uint32_t epoch)
{
    s_setEpoch = epoch;
    s_pend |= WRtcSet;
}

PA_COLD void setBacklight(uint8_t percent)
{
    s_bl    = percent > 100u ? 100u : percent;
    s_blSet = true;
    s_pend |= WBl;
}

PA_COLD void setLed(uint8_t idx, uint8_t mode, uint8_t colour)
{
    if (idx < CFG_PANEL_LEDS) {
        s_led[idx] = (uint8_t)((mode << 4) | (colour & 15u));
        s_ledSet   = true;
        s_pend |= WLed;
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"panel", "panel [led|bl|rtc|loop]: front-panel link", cmdPanel},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace PanelLink
