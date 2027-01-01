#include "board/Link.h"

#include <string.h>

#include "board/Backlight.h"
#include "board/Buzzer.h"
#include "board/Clock.h"
#include "board/Fan.h"
#include "board/KeyLeds.h"
#include "board/Power.h"
#include "board/Rtc.h"
#include "board/Sense.h"
#include "boot_map.h"
#include "board_config.h"
#include "board_info.h"
#include "board_pins.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Dma_v203.h"
#include "system/Fmt.h"
#include "system/Hal.h"

static_assert(PIN_TX_TO_BOARD == PA9 && PIN_RX_FROM_BOARD == PA10, "USART1 default pins");
static_assert(CFG_DMA_LINK_TX_CH == 4u && CFG_DMA_LINK_RX_CH == 5u, "USART1 DMA is fixed: TX ch4, RX ch5");
static_assert((CFG_LINK_TX_BUF & (CFG_LINK_TX_BUF - 1u)) == 0u, "TX ring must be a power of 2");

namespace {

constexpr uint8_t  kTx = CFG_DMA_LINK_TX_CH, kRx = CFG_DMA_LINK_RX_CH;
constexpr uint8_t  kSof = 0xA5u, kMaxLen = 32u;
constexpr uint32_t kHtie = 1u << 2;

enum Type : uint8_t {
    kHello = 0x01, kLed = 0x02, kBacklight = 0x03, kRtcSet = 0x04, kRtcGet = 0x05, kState = 0x06, kPing = 0x07, kUpdate = BOOT_T_UPDATE,
    kTheme = 0x09, kBright = 0x0A, kBuzzer = 0x0B, kSound = 0x0C, kFan = 0x0D,   /* v2 */
    kResume = 0x0E,   /* a PD power cut is coming, or not any more: include/resume_rule.h */
    kPHello = 0x81, kPKey = 0x82, kPEnc = 0x83, kPPower = 0x84, kPRtc = 0x85, kPStatus = 0x86, kPPong = 0x87,
    kPResume = 0x8E,
    kPUpdate = BOOT_T_UPDATE | 0x80,
};

uint8_t           s_rx[CFG_LINK_RX_BUF];
uint32_t          s_rxPos;                /* next byte of s_rx to parse */
uint8_t           s_tx[CFG_LINK_TX_BUF];
volatile uint32_t s_txHead, s_txTail, s_txChunk;

/* parser */
uint8_t  s_f[kMaxLen + 4u];   /* len, type, payload, crc lo, crc hi */
uint8_t  s_fn;                /* bytes in s_f; 0 = hunting the start byte */
bool     s_inFrame;
uint32_t s_frameMs;

volatile bool     s_up;
volatile bool     s_upd;     /* STATE 4, the H417 swaps its firmware: silent for some 10 s with its percent on the screen */
volatile uint32_t s_updMs;   /* since then. Never a stamp ahead of the clock: its age wraps and the screen went dark (12-28) */
volatile bool     s_prog;    /* STATE 4 or UPDATE until STATE 1 to 3: a firmware update runs. POWER light purple, keys and knob dead (owner 12-30) */
volatile bool     s_blSet;     /* the H417 sent a BACKLIGHT level since the link came up or the last switch-on */
volatile bool     s_toLoader;   /* UPDATE frame: reset into the loader once the answer is out */
bool              s_test;   /* `link inject`: frames from the console, replies kept for `link tx`, pin stays low */
volatile uint32_t s_lastRxMs;
volatile uint32_t s_frames, s_crcErr, s_lenErr, s_stale, s_txDrop, s_bytes, s_txQueued, s_txSent;

PA_COLD_DATA const uint32_t kColours[8] = {0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0000FFu,
                                           0xFFB000u, 0x00FFFFu, 0xFF00FFu, 0xFF6B00u};

uint32_t rgb(const uint8_t *p) { return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]; }
uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

uint16_t crc16(const uint8_t *p, uint32_t n)
{
    uint16_t c = 0xFFFFu;
    while (n--) {
        c = (uint16_t)(c ^ (*p++ << 8));
        for (uint8_t b = 0u; b < 8u; b++) {
            c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1);
        }
    }
    return c;
}

void kick()   /* starts the next contiguous piece of the TX ring; interrupts off or from the TX interrupt */
{
    if (s_txChunk != 0u || s_txHead == s_txTail || s_test) {
        return;
    }
    const uint32_t t = s_txTail & (CFG_LINK_TX_BUF - 1u);
    uint32_t       n = s_txHead - s_txTail;
    if (n > CFG_LINK_TX_BUF - t) {
        n = CFG_LINK_TX_BUF - t;
    }
    s_txChunk = n;
    Dma::go(kTx, &s_tx[t], (uint16_t)n);
}

void send(uint8_t type, const uint8_t *payload, uint8_t n)
{
    if (!s_up) {
        return;
    }
    uint8_t f[kMaxLen + 4u];
    f[0] = kSof;
    f[1] = (uint8_t)(n + 1u);
    f[2] = type;
    if (n) {
        memcpy(&f[3], payload, n);
    }
    const uint16_t c = crc16(&f[1], n + 2u);
    f[3 + n]         = (uint8_t)(c & 0xFFu);
    f[4 + n]         = (uint8_t)(c >> 8);
    const uint32_t len = n + 5u;

    const uint32_t m = Hal::irqDisable();
    if (CFG_LINK_TX_BUF - (s_txHead - s_txTail) < len) {
        s_txDrop++;
    } else {
        for (uint32_t i = 0u; i < len; i++) {
            s_tx[(s_txHead + i) & (CFG_LINK_TX_BUF - 1u)] = f[i];
        }
        s_txHead += len;
        s_txQueued++;
        kick();
    }
    Hal::irqRestore(m);
}

void linkUp()
{
    if (!s_up) {
        if (!s_test) {
            pinAlternate(PIN_TX_TO_BOARD, true);   /* the H417 is powered: TX may drive the line now */
        }
        s_up    = true;
        s_upd   = false;   /* it talks again */
    }
}

void linkDown()   /* interrupts off: a frame landing in between would switch TX on again half way */
{
    s_up    = false;
    s_blSet = false;
    if (!s_upd) {
        Backlight::set(0u);   /* the H417 sends its backlight and settings again after the next HELLO */
    }
    digitalWrite(PIN_TX_TO_BOARD, LOW);
    pinMode(PIN_TX_TO_BOARD, OUTPUT);   /* no drive into an unpowered H417 */
    Power::host(Power::Host::None);
}

void sendHello()
{
    const uint8_t p[5] = {CFG_LINK_PROTO_VER, FW_VERSION_MAJOR, FW_VERSION_MINOR, (uint8_t)(Rtc::valid() ? 1u : 0u), FW_VERSION_PATCH};
    send(kPHello, p, 5u);
}

/* v2 STATUS, after every PONG: in_mV u16, out_mV u16, fan_rpm u16, fan_pct u8, ntc_dC i16, flags u8. */
void sendStatus()
{
    int16_t        t;
    const bool     ntc  = Fan::tempC10(t);
    const uint32_t in   = Sense::inMv(), out = Sense::outMv(), rpm = Fan::rpm();
    const uint16_t inC  = (uint16_t)(in > 0xFFFFu ? 0xFFFFu : in);
    const uint16_t outC = (uint16_t)(out > 0xFFFFu ? 0xFFFFu : out);
    const uint16_t rpmC = (uint16_t)(rpm > 0xFFFFu ? 0xFFFFu : rpm);
    const uint16_t tC   = (uint16_t)(ntc ? t : (int16_t)CFG_LINK_NTC_NONE);
    const uint8_t  fl   = (uint8_t)((Sense::input() == Sense::Input::Good ? 1u : 0u) | (Fan::stalled() ? 2u : 0u) |
                                 (ntc ? 0u : 4u));
    const uint8_t  r[10] = {(uint8_t)inC, (uint8_t)(inC >> 8), (uint8_t)outC, (uint8_t)(outC >> 8), (uint8_t)rpmC,
                            (uint8_t)(rpmC >> 8), Fan::duty(), (uint8_t)tC, (uint8_t)(tC >> 8), fl};
    send(kPStatus, r, 10u);
}

void apply(uint8_t type, const uint8_t *p, uint8_t n)
{
    s_frames++;
    /* Any good frame proves the H417 is powered. While the link is down here it still counts it as up when only the
     * panel was reset: HELLO now, and it sends everything again (PANEL_LINK.md rule 2). */
    if (type == kHello || !s_up) {
        linkUp();
        sendHello();
    }
    switch (type) {
        case kHello: break;
        case kLed:
            if (n >= 2u) {
                const uint32_t start = p[0], cnt = p[1];
                for (uint32_t i = 0u; i < cnt && 2u + i < n; i++) {
                    const uint32_t idx = start + i;   /* not 8 bits: 255 + 1 is not LED 0 */
                    if (idx >= KeyLeds::kCount) {
                        break;   /* 24 = POWER LED: the panel owns it */
                    }
                    const uint8_t st = p[2u + i];
                    const uint8_t mode = st >> 4;
                    KeyLeds::set((uint8_t)idx, mode ? kColours[st & 7u] : 0u,
                                 mode <= KeyLeds::Pulse ? (KeyLeds::Mode)mode : KeyLeds::Steady);
                }
            }
            break;
        case kBacklight:
            if (n >= 1u && Power::on()) {   /* off is dark; Power asks for it again at the next switch-on */
                s_blSet = true;
                Backlight::set(p[0] > 100u ? 100u : p[0]);
            }
            break;
        case kRtcSet:
            if (n >= 4u) {
                Rtc::set((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
            }
            break;
        case kRtcGet: {
            const uint32_t e    = Rtc::epoch();
            const uint8_t  r[5] = {(uint8_t)(Rtc::valid() ? 1u : 0u), (uint8_t)e, (uint8_t)(e >> 8), (uint8_t)(e >> 16),
                                   (uint8_t)(e >> 24)};
            send(kPRtc, r, 5u);
            break;
        }
        case kState:
            if (n >= 1u && p[0] == 4u) {
                s_updMs = millis();
                s_upd   = true;
                s_prog  = true;
            } else if (n >= 1u && p[0] >= 1u && p[0] <= 3u) {
                s_prog = false;
                Power::host((Power::Host)p[0]);
                /* the H417 sends BACKLIGHT, if it has a level, before STATE: none came, so the screen gets the default */
                if (p[0] == (uint8_t)Power::Host::Good && Power::on() && !s_blSet) {
                    Backlight::set(CFG_BL_DEFAULT);
                }
            }
            break;
        case kPing: {
            const uint32_t t    = millis();
            const uint8_t  r[4] = {(uint8_t)t, (uint8_t)(t >> 8), (uint8_t)(t >> 16), (uint8_t)(t >> 24)};
            send(kPPong, r, 4u);
            sendStatus();
            break;
        }
        case kTheme:   /* id, or 0xFF + fx, A rgb, B rgb, period u16 */
            if (n >= 10u && p[0] == 0xFFu)   /* 0xFF, fx, A 3 B, B 3 B, period 2 B */ {
                (void)KeyLeds::custom(p[1], rgb(&p[2]), rgb(&p[5]), u16(&p[8]));
            } else if (n >= 1u && p[0] != 0xFFu) {
                (void)KeyLeds::theme(p[0]);
            }
            break;
        case kBright:
            if (n >= 1u) {
                KeyLeds::brightness(p[0]);
                KeyLeds::rest(n >= 2u ? p[1] : p[0] < CFG_LED_GLOW ? p[0] : (uint8_t)CFG_LED_GLOW);   /* one byte: a main board before 0.2.1 */
            }
            break;
        case kBuzzer:
            if (n >= 1u) {
                Buzzer::volume(p[0]);
            }
            break;
        case kSound:   /* kind 0 tone (n = Hz), 1 jingle (n = number); ms */
            if (n >= 5u && p[0] == 0u) {
                const uint16_t hz = u16(&p[1]), ms = u16(&p[3]);
                if (hz >= CFG_BUZ_MIN_HZ && hz <= CFG_BUZ_MAX_HZ && ms >= CFG_BUZ_TONE_MIN_MS && ms <= CFG_BUZ_TONE_MAX_MS) {
                    Buzzer::tone(hz, ms);
                }
            } else if (n >= 3u && p[0] == 1u) {
                const uint16_t j = u16(&p[1]);
                if (j <= 0xFFu) {
                    (void)Buzzer::jingle((uint8_t)j);
                }
            }
            break;
        case kFan:
            if (n >= 1u) {
                Fan::mode(p[0]);
            }
            break;
        case kResume:
            if (n >= 1u) {
                const uint8_t a = Power::resume(p[0]);   /* marked before the answer goes */
                send(kPResume, &a, 1u);
            }
            break;
        case kUpdate:
            send(kPUpdate, nullptr, 0u);
            s_toLoader = true;
            s_updMs    = millis();
            s_upd = s_prog = true;
            break;
        default: break;
    }
}

void feed(uint8_t b, uint32_t ms);

/* A start byte proved wrong: drop it and look for the next one in what was already taken. */
void resync(uint32_t ms)
{
    uint8_t keep[sizeof(s_f)];
    const uint8_t k = s_fn;
    memcpy(keep, s_f, k);
    s_fn      = 0u;
    s_inFrame = false;
    for (uint8_t i = 0u; i < k; i++) {
        feed(keep[i], ms);
    }
}

void feed(uint8_t b, uint32_t ms)
{
    if (s_inFrame && ms - s_frameMs > CFG_LINK_FRAME_MS) {
        s_stale++;
        s_inFrame = false;
        s_fn      = 0u;
    }
    if (!s_inFrame) {
        if (b == kSof) {
            s_inFrame = true;
            s_fn      = 0u;
            s_frameMs = ms;
        }
        return;
    }
    s_f[s_fn++] = b;
    const uint8_t len = s_f[0];
    if (len == 0u || len > kMaxLen) {
        s_lenErr++;
        resync(ms);
        return;
    }
    if (s_fn < len + 3u) {
        return;
    }
    const uint16_t c = crc16(s_f, len + 1u);
    if ((uint8_t)(c & 0xFFu) != s_f[len + 1u] || (uint8_t)(c >> 8) != s_f[len + 2u]) {
        s_crcErr++;
        resync(ms);
        return;
    }
    s_inFrame  = false;
    s_fn       = 0u;
    s_lastRxMs = ms;
    apply(s_f[1], &s_f[2], (uint8_t)(len - 1u));
}

/* Everything the RX DMA has written since the last call. */
void drain()
{
    const uint32_t w  = (CFG_LINK_RX_BUF - Dma::ch(kRx)->CNTR) % CFG_LINK_RX_BUF;   /* CNTR 0, before its reload: position 0. Not reached, the loop below has no end */
    const uint32_t ms = millis();
    while (s_rxPos != w) {
        feed(s_rx[s_rxPos], ms);
        s_bytes++;
        s_rxPos = (s_rxPos + 1u) % CFG_LINK_RX_BUF;
    }
}

}  // namespace

extern "C" void DMA1_Channel5_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel5_IRQHandler(void)
{
    DMA1->INTFCR = Dma::all(kRx);
    drain();
}

extern "C" void USART1_IRQHandler(void) PA_IRQ;
extern "C" void USART1_IRQHandler(void)
{
    if (USART1->STATR & USART_STATR_IDLE) {
        (void)USART1->DATAR;   /* STATR then DATAR clears IDLE */
        drain();
    }
}

extern "C" void DMA1_Channel4_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel4_IRQHandler(void)
{
    DMA1->INTFCR = Dma::all(kTx);
    s_txTail += s_txChunk;
    s_txSent += s_txChunk;
    s_txChunk = 0u;
    kick();
}

PA_COLD Ladder::Status Link::begin()
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);
    USART1->CTLR1 = 0u;
    USART1->BRR   = (uint16_t)(Clock::pclk2Hz() / CFG_LINK_BAUD);
    USART1->CTLR2 = 0u;
    USART1->CTLR3 = USART_CTLR3_DMAT | USART_CTLR3_DMAR;

    Dma::setup(kRx, &USART1->DATAR, false, true, Dma::kPlMedium, true);
    Dma::ch(kRx)->CFGR |= kHtie;
    Dma::go(kRx, s_rx, CFG_LINK_RX_BUF);
    Dma::setup(kTx, &USART1->DATAR, true, false, Dma::kPlMedium, true);
    s_rxPos = 0u;

    USART1->CTLR1 = USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE | USART_CTLR1_IDLEIE;
    NVIC_EnableIRQ(DMA1_Channel5_IRQn);
    NVIC_EnableIRQ(DMA1_Channel4_IRQn);
    NVIC_EnableIRQ(USART1_IRQn);
    if (Backlight::level() != 0u) {
        s_updMs = millis();
        s_upd   = true;   /* lit through a restart: dark again if the H417 stays silent (CFG_LINK_UPDATE_MS) */
    }
    /* TX_TO_BOARD stays the low GPIO the pins rung left it: the H417 may be unpowered */
    return Ladder::OK;
}

void Link::task()
{
    if (s_up && msSince(s_lastRxMs) >= CFG_LINK_TIMEOUT_MS) {
        const uint32_t m = Hal::irqDisable();
        if (msSince(s_lastRxMs) >= CFG_LINK_TIMEOUT_MS) {   /* no frame since the check above */
            linkDown();
        }
        Hal::irqRestore(m);
    }
    if ((s_upd || s_prog) && msSince(s_updMs) >= CFG_LINK_UPDATE_MS) {   /* it did not come back: dark, as for any silent H417. Or it did and never said good */
        s_upd = s_prog = false;
        if (!s_up) {
            Backlight::set(0u);
        }
    }
    const uint8_t k = Power::takeNotice();
    if (k != 0u) {
        power(k);
    }
    if (s_toLoader && s_txHead == s_txTail && s_txChunk == 0u && (s_test || (USART1->STATR & USART_STATR_TC))) {
        Hal::rebootToLoader();   /* answer sent; the H417 now talks to the loader (include/boot_map.h) */
    }
}

PA_COLD Ladder::Status Link::verify(char *detail, size_t n)
{
    const bool on = (USART1->CTLR1 & USART_CTLR1_UE) && (Dma::ch(kRx)->CFGR & Dma::kEn);
    if (!on) {
        Fmt::format(detail, n, "USART1 CTLR1 0x%04x, RX DMA %s", (unsigned)USART1->CTLR1,
                    (Dma::ch(kRx)->CFGR & Dma::kEn) ? "on" : "off");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "USART1 %lu baud, DMA ch%u/ch%u, %s",
                (unsigned long)(Clock::pclk2Hz() / USART1->BRR), (unsigned)kTx, (unsigned)kRx, s_up ? "up" : "waiting for HELLO");
    return Ladder::OK;
}

bool Link::up() { return s_up; }

void Link::replay()
{
    s_blSet = false;
    if (s_up) {
        sendHello();
    }
}

/* 1 Mbaud needs a whole divider of at least 16. Without one (HSI 8 MHz, no PLL) the link stays off. */
PA_COLD void Link::retune()
{
    const uint32_t p = Clock::pclk2Hz();
    const uint32_t m = Hal::irqDisable();
    if (p % CFG_LINK_BAUD == 0u && p / CFG_LINK_BAUD >= 16u) {
        USART1->BRR = (uint16_t)(p / CFG_LINK_BAUD);
    } else {
        USART1->CTLR1 &= (uint16_t)~USART_CTLR1_UE;
        if (s_up) {
            linkDown();
        }
    }
    Hal::irqRestore(m);
}

void Link::key(uint8_t id, uint8_t kind)
{
    const uint8_t p[2] = {id, kind};
    send(kPKey, p, 2u);
}

void Link::enc(int32_t d)
{
    const int8_t v = (int8_t)(d > 127 ? 127 : d < -127 ? -127 : d);
    send(kPEnc, (const uint8_t *)&v, 1u);
}

bool Link::programming() { return s_prog; }

void Link::power(uint8_t kind) { send(kPPower, &kind, 1u); }

PA_COLD static uint8_t hexNib(char c)
{
    return (uint8_t)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
}

/* link inject A5 03 01 01 00 1D 1B   (bytes as hex, spaces optional): fed to the parser as if received.
 * link tx: prints and clears what the panel queued to send. link test off: back to the real line. */
PA_COLD static void cmdLink(uint8_t argc, char **argv)
{
    if (argc >= 2u && strcmp(argv[1], "inject") == 0) {
        if (!s_up) {
            s_test = true;
        }
        if (!s_test) {
            Debug::printf("  link is up on the real line: no inject\r\n");
            return;
        }
        const uint32_t ms = millis();
        for (uint8_t a = 2u; a < argc; a++) {
            for (const char *c = argv[a]; c[0] && c[1]; c += 2) {
                feed((uint8_t)(hexNib(c[0]) << 4 | hexNib(c[1])), ms);
            }
        }
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "tx") == 0) {
        Debug::printf("  tx:");
        while (s_txTail != s_txHead) {
            Debug::printf(" %02X", (unsigned)s_tx[s_txTail & (CFG_LINK_TX_BUF - 1u)]);
            s_txTail++;
        }
        Debug::printf("\r\n");
        return;
    }
    if (argc >= 3u && strcmp(argv[1], "test") == 0) {
        if (s_up) {
            const uint32_t m = Hal::irqDisable();
            linkDown();
            Hal::irqRestore(m);
        }
        s_test = false;
        s_txTail = s_txHead;
        return;
    }
    Debug::printf("  %s%s  frames %lu  bytes %lu  crc err %lu  len err %lu  stale %lu  tx drop %lu  last rx %lu ms ago\r\n"
                  "  tx frames %lu  tx bytes sent %lu  pending %lu  USART1 STATR 0x%02x CTLR1 0x%04x CTLR3 0x%02x  ch4 CFGR 0x%04x CNTR %u\r\n",
                  s_up ? "up" : "down", s_test ? " (test)" : "", (unsigned long)s_frames, (unsigned long)s_bytes, (unsigned long)s_crcErr,
                  (unsigned long)s_lenErr, (unsigned long)s_stale, (unsigned long)s_txDrop,
                  (unsigned long)msSince(s_lastRxMs), (unsigned long)s_txQueued, (unsigned long)s_txSent,
                  (unsigned long)(s_txHead - s_txTail), (unsigned)USART1->STATR, (unsigned)USART1->CTLR1,
                  (unsigned)USART1->CTLR3, (unsigned)Dma::ch(kTx)->CFGR, (unsigned)Dma::ch(kTx)->CNTR);
}

PA_COLD_DATA const Console::Cmd Link::cmds[] = {
    {"link", "H417 link: state; link inject <hex>, link tx, link test off", cmdLink},
};
const uint8_t Link::kCmdCount = sizeof(Link::cmds) / sizeof(Link::cmds[0]);
