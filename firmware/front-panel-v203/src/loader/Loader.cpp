/*
 * Loader.cpp - the front panel update loader (FIRMWARE-LIST item 18), flash 0 to 0x1EFF. Own compile
 * (tools/loader_pack.py), no SDK code linked, interrupts off: poll() does one step per pass and returns.
 *
 * Reset:
 *   1. PWR_HOLD and the backlight back to their saved level at once (include/reset_rule.h: watchdog or software reset only), LED data
 *      lines and the link TX low.
 *   2. Record and firmware CRC32 checked (CRC unit fed by DMA from flash).
 *   3. Firmware valid and no request in BKP DATAR3: start it, chip as after reset (no clock, UART or DMA left on).
 *      Otherwise update mode: HSE x4 = 100 MHz, console UART4 115200 and link USART1 1 Mbaud, both with DMA, the
 *      same frames on both (include/boot_map.h). Valid firmware and no frame for BOOT_IDLE_MS: reset into it.
 *
 * Runs from RAM (start.S, loader.ld): no flash read while a page is erased or programmed. Bench 12-20, run from
 * flash: the page program stayed BUSY after its 64 words and the core then stalled. The record is cached for INFO.
 * Flash: fast page erase and program, 256 B (RM 32.5.6, 32.5.7), each page read back. The record page is erased at
 * START and written last, after the CRC of the whole firmware matched: a cut update leaves no record, and the loader
 * stays. Sources: RM V2.5 ch. 3 (RCC), 11 (DMA), 25 (USART), 32 (flash), CRC unit chapter.
 */
#include <stddef.h>
#include <stdint.h>

#include "ch32v20x.h"

#include "boot_map.h"
#include "reset_rule.h"

extern "C" void loaderMain();
extern "C" void loaderTrap();   /* start.S: system reset */

namespace {

/* ------------------------------------------------------------------ pins (board_pins.h, checked in board/Pins.cpp) */

constexpr uint32_t kOutPp = 0x2u, kAfPp = 0xBu, kInPull = 0x8u;   /* CFGLR nibble: MODE + CNF, RM GPIO chapter */
constexpr uint32_t kLinkLostMs = 3000u;   /* = CFG_LINK_TIMEOUT_MS */
constexpr uint32_t kPwrKey = 0u, kPwrHold = 3u, kLedMcu = 8u, kLinkTx = 9u, kDbgTx = 5u;   /* GPIOA */
constexpr uint32_t kLedPwr = 15u, kDbgRx = 5u, kBacklight = 6u;              /* GPIOB */

void pinCfg(GPIO_TypeDef *g, uint32_t pin, uint32_t cfg)
{
    volatile uint32_t *r = pin < 8u ? &g->CFGLR : &g->CFGHR;
    const uint32_t     s = (pin & 7u) * 4u;
    *r                   = (*r & ~(15u << s)) | (cfg << s);
}

void pinOut(GPIO_TypeDef *g, uint32_t pin, bool high)
{
    if (high) {
        g->BSHR = 1u << pin;
    } else {
        g->BCR = 1u << pin;
    }
    pinCfg(g, pin, kOutPp);
}

void pinIn(GPIO_TypeDef *g, uint32_t pin)   /* input with pull-up: ODR 1 selects up */
{
    g->BSHR = 1u << pin;
    pinCfg(g, pin, kInPull);
}

/* ------------------------------------------------------------------ backlight: TIM4 CH1, as board/Backlight.cpp */

constexpr uint32_t kTim4En = 1u << 2;   /* RCC APB1PCENR */
uint32_t s_light;   /* %, 0 = off */

void lightTune(uint32_t hz)   /* 25 kHz at this timer clock, duty = the square of the level */
{
    const uint32_t n = hz / 25000u;
    TIM4->ATRLR      = (uint16_t)(n - 1u);
    TIM4->CH1CVR     = (uint16_t)(n * s_light * s_light / 10000u);
    TIM4->SWEVGR     = 1u;   /* UG: both at once */
}

void lightOn(uint32_t percent)
{
    if (percent == 0u || percent > 100u) {
        return;
    }
    s_light = percent;
    RCC->APB1PCENR |= kTim4En;
    TIM4->PSC     = 0u;
    TIM4->CHCTLR1 = 0x68u;   /* OC1 PWM mode 1, preload */
    TIM4->CCER    = 1u;      /* CC1E */
    lightTune(8000000u);
    TIM4->CTLR1 = 0x81u;     /* ARPE, CEN */
    pinCfg(GPIOB, kBacklight, kAfPp);
}

void lightOff()
{
    s_light = 0u;
    pinOut(GPIOB, kBacklight, false);
}

/* ------------------------------------------------------------------ time: SysTick, HCLK / 8, update mode only */

volatile uint32_t *const kStkCntL = reinterpret_cast<volatile uint32_t *>(0xE000F008u);   /* SysTick CNT low word */
uint32_t s_perMs = 1000u;   /* HSI 8 MHz / 8 */
uint32_t s_ms, s_last, s_rem;

uint32_t ms()
{
    const uint32_t c = *kStkCntL;
    s_rem += c - s_last;
    s_last = c;
    s_ms += s_rem / s_perMs;
    s_rem %= s_perMs;
    return s_ms;
}

/* ------------------------------------------------------------------ CRC16 (link frames) and CRC32 unit */

uint16_t crc16(const uint8_t *p, uint32_t n)
{
    uint16_t c = 0xFFFFu;
    for (uint32_t i = 0u; i < n; i++) {
        c = (uint16_t)(c ^ (p[i] << 8));
        for (uint8_t b = 0u; b < 8u; b++) {
            c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1);
        }
    }
    return c;
}

constexpr uint32_t kDmaEn = 1u, kDmaDir = 1u << 4, kDmaCirc = 1u << 5, kDmaMinc = 1u << 7;
constexpr uint32_t kDmaP32 = 2u << 8, kDmaM32 = 2u << 10, kDmaM2m = 1u << 14;
constexpr uint8_t  kCrcCh = 2u;

uint32_t tcif(uint8_t ch) { return 2u << ((ch - 1u) * 4u); }
uint32_t allf(uint8_t ch) { return 15u << ((ch - 1u) * 4u); }

/* Words of flash into the CRC unit by DMA (memory to memory). Done when tcif(kCrcCh) is set; result CRC->DATAR. */
void crcStart(uint32_t addr, uint32_t bytes)
{
    RCC->AHBPCENR |= RCC_CRCEN | RCC_DMA1EN;
    CRC->CTLR             = 1u;   /* RESET: DATAR = 0xFFFFFFFF */
    DMA1_Channel2->CFGR   = 0u;
    DMA1->INTFCR          = allf(kCrcCh);
    DMA1_Channel2->PADDR  = (uint32_t)&CRC->DATAR;
    DMA1_Channel2->MADDR  = BOOT_FLASH_BUS + addr;
    DMA1_Channel2->CNTR   = bytes / 4u;
    DMA1_Channel2->CFGR   = kDmaM2m | kDmaP32 | kDmaM32 | kDmaMinc | kDmaDir | kDmaEn;
}

/* A transfer error stops the channel without tcif: that is an end too, and never a match. */
bool crcErr() { return (DMA1->INTFR & (8u << ((kCrcCh - 1u) * 4u))) != 0u; }
bool crcDone() { return crcErr() || (DMA1->INTFR & tcif(kCrcCh)) != 0u; }

/* ------------------------------------------------------------------ record */

struct Record {
    uint32_t magic, len, crc, notMagic;
};

const Record *record() { return reinterpret_cast<const Record *>(BOOT_RECORD_ADDR); }

bool recordSane()
{
    const Record *r = record();
    return r->magic == BOOT_RECORD_MAGIC && r->notMagic == ~BOOT_RECORD_MAGIC && r->len != 0u &&
           r->len <= BOOT_APP_BYTES && (r->len & 3u) == 0u;
}

uint32_t s_recLen, s_recCrc;   /* the record as last read or written: INFO never reads flash */

void recordCache()
{
    const bool ok = recordSane();
    s_recLen      = ok ? record()->len : 0u;
    s_recCrc      = ok ? record()->crc : 0u;
}

/* ------------------------------------------------------------------ flash: one 256 B page, erase + program + read back */

enum class Fl : uint8_t { Idle, Erase, Fill, Prog, Done };
constexpr uint32_t kBsy = 1u << 0, kWrBsy = 1u << 1, kWrPrtErr = 1u << 4, kEop = 1u << 5;
constexpr uint32_t kStrt = 1u << 6, kLock = 1u << 7, kFlock = 1u << 15, kFtpg = 1u << 16, kFter = 1u << 17,
                   kPgStrt = 1u << 21;

alignas(4) uint8_t s_page[BOOT_PAGE_BYTES];
Fl       s_fl;
uint32_t s_flAddr, s_flWord;
bool     s_flEraseOnly, s_flOk;

void unlock()
{
    if (FLASH->CTLR & kLock) {
        FLASH->KEYR = 0x45670123u;
        FLASH->KEYR = 0xCDEF89ABu;
    }
    if (FLASH->CTLR & kFlock) {
        FLASH->MODEKEYR = 0x45670123u;
        FLASH->MODEKEYR = 0xCDEF89ABu;
    }
}

void flashStart(uint32_t addr, bool eraseOnly)
{
    unlock();
    s_flAddr      = addr;
    s_flEraseOnly = eraseOnly;
    s_flOk        = false;
    FLASH->STATR  = kEop | kWrPrtErr;
    FLASH->CTLR |= kFter;
    FLASH->ADDR = BOOT_FLASH_BUS + addr;
    FLASH->CTLR |= kStrt;
    s_fl = Fl::Erase;
}

void flashPoll()
{
    switch (s_fl) {
        case Fl::Erase:
            if (FLASH->STATR & kBsy) {
                return;
            }
            FLASH->CTLR &= ~kFter;
            if (FLASH->STATR & kWrPrtErr) {
                s_fl = Fl::Done;
                return;
            }
            FLASH->STATR = kEop;
            if (s_flEraseOnly) {
                s_flOk = true;
                s_fl   = Fl::Done;
                return;
            }
            FLASH->CTLR |= kFtpg;
            s_flWord = 0u;
            s_fl     = Fl::Fill;
            return;
        case Fl::Fill:
            if (FLASH->STATR & kWrBsy) {
                return;   /* RM 32.5.6 step 6: each word, the last one too, before the next write or PG_STRT */
            }
            if (s_flWord < BOOT_PAGE_BYTES / 4u) {
                reinterpret_cast<volatile uint32_t *>(BOOT_FLASH_BUS + s_flAddr)[s_flWord] =
                    reinterpret_cast<const uint32_t *>(s_page)[s_flWord];
                s_flWord++;
                return;
            }
            /* Bench 12-20: PG_STRT set while the 64th word was still WR_BSY was lost; BSY then stayed 1 for good. */
            FLASH->CTLR |= kPgStrt;
            s_fl = Fl::Prog;
            return;
        case Fl::Prog: {
            if (FLASH->STATR & kBsy) {
                return;
            }
            FLASH->CTLR &= ~kFtpg;
            const bool err = (FLASH->STATR & kWrPrtErr) != 0u;
            FLASH->STATR   = kEop | kWrPrtErr;
            const volatile uint32_t *f = reinterpret_cast<const volatile uint32_t *>(BOOT_FLASH_BUS + s_flAddr);
            const uint32_t          *w = reinterpret_cast<const uint32_t *>(s_page);
            uint32_t                 bad = err ? 1u : 0u;
            for (uint32_t i = 0u; i < BOOT_PAGE_BYTES / 4u; i++) {
                bad |= f[i] ^ w[i];
            }
            s_flOk = bad == 0u;
            s_fl   = Fl::Done;
            return;
        }
        default: return;
    }
}

/* ------------------------------------------------------------------ ports: UART + RX ring (DMA circular) + TX (DMA) */

constexpr uint8_t  kSof = 0xA5u;
constexpr uint32_t kRing = 256u, kOut = 320u, kFrameMs = 50u;

struct Port {
    USART_TypeDef       *u;
    DMA_Channel_TypeDef *rxCh, *txCh;
    uint8_t              txN;
    bool                 on, busy, in, txOff;   /* txOff: TX pin held low, nothing queued (link: H417 not heard yet) */
    uint32_t             pos, outN, frameMs, heardMs;
    uint16_t             fn;
    uint8_t              ring[kRing];
    uint8_t              f[262];   /* len, type, payload, crc lo, crc hi */
    uint8_t              out[kOut], dma[kOut];
};

Port s_dbg, s_link;   /* .bss: the buffers take no flash; portOpen() names the hardware */

void portOpen(Port &p, USART_TypeDef *u, DMA_Channel_TypeDef *rxCh, DMA_Channel_TypeDef *txCh, uint8_t txN,
              uint32_t pclk, uint32_t baud)
{
    p.u                  = u;
    p.rxCh               = rxCh;
    p.txCh               = txCh;
    p.txN                = txN;
    p.u->CTLR1           = 0u;
    p.u->BRR             = (uint16_t)((pclk + baud / 2u) / baud);
    p.u->CTLR3           = (1u << 6) | (1u << 7);   /* DMAR, DMAT */
    p.rxCh->CFGR         = 0u;
    p.rxCh->PADDR        = (uint32_t)&p.u->DATAR;
    p.rxCh->MADDR        = (uint32_t)p.ring;
    p.rxCh->CNTR         = kRing;
    p.rxCh->CFGR         = kDmaMinc | kDmaCirc | kDmaEn;
    p.txCh->CFGR         = 0u;
    p.txCh->PADDR        = (uint32_t)&p.u->DATAR;
    p.u->CTLR1           = (1u << 13) | (1u << 3) | (1u << 2);   /* UE, TE, RE */
    p.on                 = true;
}

void put(Port &p, const uint8_t *b, uint32_t n)
{
    if (!p.on || p.txOff || p.outN + n > kOut) {
        return;
    }
    for (uint32_t i = 0u; i < n; i++) {
        p.out[p.outN + i] = b[i];
    }
    p.outN += n;
}

void text(Port &p, const char *s)
{
    uint32_t n = 0u;
    while (s[n] != '\0') {
        n++;
    }
    put(p, reinterpret_cast<const uint8_t *>(s), n);
}

void frame(Port &p, uint8_t type, const uint8_t *pl, uint32_t n)
{
    uint8_t f[40];
    f[0] = kSof;
    f[1] = (uint8_t)(n + 1u);
    f[2] = type;
    for (uint32_t i = 0u; i < n; i++) {
        f[3u + i] = pl[i];
    }
    const uint16_t c = crc16(&f[1], n + 2u);
    f[3u + n]        = (uint8_t)c;
    f[4u + n]        = (uint8_t)(c >> 8);
    put(p, f, n + 5u);
}

bool txIdle(const Port &p) { return !p.on || p.txOff || (!p.busy && p.outN == 0u && (p.u->STATR & (1u << 6)) != 0u); }   /* TC */

void pump(Port &p)
{
    if (!p.on) {
        return;
    }
    if (p.busy && (DMA1->INTFR & tcif(p.txN))) {
        DMA1->INTFCR = allf(p.txN);
        p.busy       = false;
    }
    if (p.busy || p.outN == 0u) {
        return;
    }
    for (uint32_t i = 0u; i < p.outN; i++) {
        p.dma[i] = p.out[i];
    }
    p.u->STATR    = (uint16_t)~(1u << 6);   /* TC is write-0-to-clear: set again only once this answer is out (BOOT waits on it) */
    p.txCh->CFGR  = 0u;
    p.txCh->MADDR = (uint32_t)p.dma;
    p.txCh->CNTR  = p.outN;
    p.txCh->CFGR  = kDmaMinc | kDmaDir | kDmaEn;
    p.outN        = 0u;
    p.busy        = true;
}

/* ------------------------------------------------------------------ update state */

enum class Op : uint8_t { None, Start, Page, EndPage, EndCrc, Record, Check };

bool     s_request, s_valid, s_started, s_hse, s_update, s_failed;   /* s_failed: whole firmware, but three starts without a good one */
Op       s_op;
Port    *s_opPort;
uint32_t s_total, s_want, s_next, s_lastN, s_lastFrameMs, s_crcGot;
bool     s_bootPending;

uint32_t u32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

void le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

void answer(Port &p, uint8_t type, uint8_t st, uint32_t extra = 0u, bool withExtra = false)
{
    uint8_t a[9];
    a[0] = st;
    le32(&a[1], s_next);
    le32(&a[5], extra);
    frame(p, (uint8_t)(type | 0x80u), a, withExtra ? 9u : 5u);
}

void pageClear()
{
    for (uint32_t i = 0u; i < BOOT_PAGE_BYTES; i++) {
        s_page[i] = 0xFFu;
    }
}

void handle(Port &p, uint8_t type, const uint8_t *d, uint32_t n)
{
    if (type < BOOT_T_START || type > BOOT_T_INFO) {
        return;   /* HELLO, PING and other firmware frames: no answer, and they do not hold off the idle exit */
    }
    s_lastFrameMs = ms();
    if (s_op != Op::None && type != BOOT_T_INFO) {
        answer(p, type, BOOT_ST_BUSY);
        return;
    }
    switch (type) {
        case BOOT_T_INFO: {   /* answers while busy too: the job state is in it */
            uint8_t a[28];
            a[0] = BOOT_ST_OK;
            a[1] = BOOT_LOADER_VER;
            a[2] = (uint8_t)((s_valid ? 1u : 0u) | (s_started ? 2u : 0u) | (s_hse ? 4u : 0u) | (s_request ? 8u : 0u) | (s_failed ? 16u : 0u));
            a[3] = 0u;
            le32(&a[4], s_recLen);
            le32(&a[8], s_recCrc);
            le32(&a[12], s_next);
            a[16] = (uint8_t)s_op;
            a[17] = (uint8_t)s_fl;
            a[18] = (uint8_t)s_flWord;
            a[19] = 0u;
            le32(&a[20], FLASH->STATR);
            le32(&a[24], FLASH->CTLR);
            frame(p, BOOT_T_INFO | 0x80u, a, 28u);
            return;
        }
        case BOOT_T_START: {
            if (n != 8u) {
                answer(p, type, BOOT_ST_LEN);
                return;
            }
            const uint32_t len = u32(d);
            if (len == 0u || len > BOOT_APP_BYTES || (len & 3u) != 0u) {
                answer(p, type, BOOT_ST_LEN);
                return;
            }
            s_total   = len;
            s_want    = u32(d + 4);
            s_next    = 0u;
            s_lastN   = 0u;
            s_valid   = false;
            s_started = true;
            s_recLen  = 0u;
            s_recCrc  = 0u;
            pageClear();
            s_op     = Op::Start;
            s_opPort = &p;
            flashStart(BOOT_RECORD_ADDR, true);
            return;
        }
        case BOOT_T_DATA: {
            if (!s_started) {
                answer(p, type, BOOT_ST_STATE);
                return;
            }
            if (n < 5u) {
                answer(p, type, BOOT_ST_LEN);
                return;
            }
            const uint32_t off = u32(d), k = n - 4u;
            if (s_lastN != 0u && off + k == s_next && k == s_lastN) {
                answer(p, type, BOOT_ST_OK);   /* repeat of the last one: its answer was lost */
                return;
            }
            if (off != s_next) {
                answer(p, type, BOOT_ST_SEQ);
                return;
            }
            if ((k & 3u) != 0u || k > BOOT_DATA_BYTES || off + k > s_total ||
                (off % BOOT_PAGE_BYTES) + k > BOOT_PAGE_BYTES) {
                answer(p, type, BOOT_ST_LEN);
                return;
            }
            for (uint32_t i = 0u; i < k; i++) {
                s_page[(off % BOOT_PAGE_BYTES) + i] = d[4u + i];
            }
            s_next += k;
            s_lastN = k;
            if (s_next % BOOT_PAGE_BYTES == 0u) {
                s_op     = Op::Page;
                s_opPort = &p;
                flashStart(BOOT_APP_ADDR + off - (off % BOOT_PAGE_BYTES), false);
                return;
            }
            answer(p, type, BOOT_ST_OK);
            return;
        }
        case BOOT_T_END:
            if (!s_started || s_next != s_total) {
                answer(p, type, s_started ? BOOT_ST_LEN : BOOT_ST_STATE);
                return;
            }
            s_opPort = &p;
            if (s_next % BOOT_PAGE_BYTES != 0u) {
                s_op = Op::EndPage;
                flashStart(BOOT_APP_ADDR + s_next - (s_next % BOOT_PAGE_BYTES), false);
                return;
            }
            s_op = Op::EndCrc;
            crcStart(BOOT_APP_ADDR, s_total);
            return;
        case BOOT_T_BOOT:
            if (!s_valid) {
                answer(p, type, BOOT_ST_STATE);
                return;
            }
            answer(p, type, BOOT_ST_OK);
            s_bootPending = true;
            return;
        default: return;   /* other link frames (HELLO, PING ...) are the firmware's */
    }
}

/* One job finished (flash page or CRC): next step or the held answer. */
void opStep()
{
    Port &p = *s_opPort;
    switch (s_op) {
        case Op::Start:
            if (s_fl != Fl::Done) {
                return;
            }
            s_fl = Fl::Idle;
            s_op = Op::None;
            if (!s_flOk) {
                s_started = false;
            }
            answer(p, BOOT_T_START, s_flOk ? BOOT_ST_OK : BOOT_ST_FLASH);
            return;
        case Op::Page:
            if (s_fl != Fl::Done) {
                return;
            }
            s_fl = Fl::Idle;
            s_op = Op::None;
            if (s_flOk) {
                pageClear();
            } else {
                s_next -= s_lastN;   /* not written: the sender repeats its last frame, s_page keeps the rest of the page */
                s_lastN = 0u;
            }
            answer(p, BOOT_T_DATA, s_flOk ? BOOT_ST_OK : BOOT_ST_FLASH);
            return;
        case Op::EndPage:
            if (s_fl != Fl::Done) {
                return;
            }
            s_fl = Fl::Idle;
            if (!s_flOk) {
                s_op = Op::None;   /* s_page is kept: END again writes it again */
                answer(p, BOOT_T_END, BOOT_ST_FLASH);
                return;
            }
            s_op = Op::EndCrc;
            crcStart(BOOT_APP_ADDR, s_total);
            return;
        case Op::EndCrc: {
            if (!crcDone()) {
                return;
            }
            s_crcGot = CRC->DATAR;
            if (crcErr() || s_crcGot != s_want) {
                s_op = Op::None;
                answer(p, BOOT_T_END, BOOT_ST_CRC, s_crcGot, true);
                return;
            }
            pageClear();
            const uint32_t rec[4] = {BOOT_RECORD_MAGIC, s_total, s_want, ~BOOT_RECORD_MAGIC};
            for (uint32_t i = 0u; i < 16u; i++) {
                s_page[i] = reinterpret_cast<const uint8_t *>(rec)[i];
            }
            s_op = Op::Record;
            flashStart(BOOT_RECORD_ADDR, false);
            return;
        }
        case Op::Record:
            if (s_fl != Fl::Done) {
                return;
            }
            s_fl = Fl::Idle;
            s_op = Op::None;
            pageClear();
            s_valid   = s_flOk && recordSane();
            s_started = false;
            recordCache();
            s_failed    = false;
            BKP->DATAR3 = s_valid ? (uint16_t)BOOT_TRIAL_NEW : 0u;
            answer(p, BOOT_T_END, s_valid ? BOOT_ST_OK : BOOT_ST_FLASH, s_crcGot, true);
            return;
        default: return;
    }
}

void ready(Port &p)
{
    const uint8_t rdy[2] = {BOOT_LOADER_VER, (uint8_t)((s_valid ? 1u : 0u) | (s_hse ? 4u : 0u) | (s_request ? 8u : 0u))};
    frame(p, BOOT_T_READY | 0x80u, rdy, 2u);
}

/* Link TX drive, as the firmware's Link (linkUp / linkDown): PA9 stays a low output until a good frame shows the H417
 * is powered, and goes back to low after CFG_LINK_TIMEOUT_MS (3 s) without one. No drive into an unpowered H417. */
void linkHeard(uint32_t now)
{
    s_link.heardMs = now;
    if (s_link.txOff) {
        pinCfg(GPIOA, kLinkTx, kAfPp);
        s_link.txOff = false;
        ready(s_link);
    }
}

void linkSilent(uint32_t now)
{
    if (s_link.on && !s_link.txOff && txIdle(s_link) && now - s_link.heardMs > kLinkLostMs) {
        pinOut(GPIOA, kLinkTx, false);
        s_link.txOff = true;
    }
}

void feed(Port &p, uint8_t b, uint32_t now)
{
    if (p.in && now - p.frameMs > kFrameMs) {
        p.in = false;   /* a frame that stopped half way */
    }
    if (!p.in) {
        if (b == kSof) {
            p.in      = true;
            p.fn      = 0u;
            p.frameMs = now;
        }
        return;
    }
    p.f[p.fn++] = b;
    const uint8_t len = p.f[0];
    if (len == 0u) {
        p.in = false;
        return;
    }
    if (p.fn < len + 3u) {
        return;
    }
    p.in             = false;
    const uint16_t c = crc16(p.f, len + 1u);
    if ((uint8_t)c == p.f[len + 1u] && (uint8_t)(c >> 8) == p.f[len + 2u]) {
        if (&p == &s_link) {
            linkHeard(now);
        }
        handle(p, p.f[1], &p.f[2], len - 1u);
    }
}

void rx(Port &p, uint32_t now)
{
    if (!p.on) {
        return;
    }
    /* CNTR reads 0 between the last byte of the ring and its reload: position 0, not 256. As 256 the whole ring was read a second time: a block lost,
     * or taken twice and answered BUSY (install of 12-30). */
    const uint32_t w = (kRing - p.rxCh->CNTR) % kRing;
    for (uint32_t k = 0u; p.pos != w && k < kRing; k++) {
        feed(p, p.ring[p.pos], now);
        p.pos = (p.pos + 1u) % kRing;
    }
}

/* ------------------------------------------------------------------ start the firmware, or enter update mode */

[[noreturn]] void startApp()
{
    DMA1_Channel2->CFGR = 0u;
    DMA1->INTFCR        = allf(kCrcCh);
    CRC->CTLR           = 1u;
    RCC->AHBPCENR       = RCC_SRAMEN | RCC_FLITFEN;   /* reset value */
    RCC->APB1PCENR      = s_light != 0u ? kTim4En : 0u;   /* the screen stays lit: Backlight::begin takes it over */
    RCC->APB2PCENR      = RCC_IOPAEN | RCC_IOPBEN;    /* PWR_HOLD and the LED lines stay driven */
    reinterpret_cast<void (*)()>(BOOT_APP_ADDR)();
    for (;;) {
        loaderTrap();
    }
}

/* boot_map.h, Trial. true = start it. The watchdog runs with its reset values, about 0.4 s; the firmware sets its own in its first 10 ms. */
bool trialStart()
{
    const uint32_t v = BKP->DATAR3 & 0xFFFFu, kind = v & 0xFF00u;
    if (v == BOOT_TRIAL_OK || *reinterpret_cast<const uint32_t *>(BOOT_APP_ADDR + record()->len - 4u) != BOOT_TRIAL_MARK) {
        return true;
    }
    uint32_t n = kind == BOOT_TRIAL_NEW || kind == BOOT_TRIAL_ANY ? v & 0xFFu : 0u;
    /* the flag itself, not ResetRule::cause(): firmware that hangs never clears the flags, and the power-on one hides the watchdog's (emulator 12-30) */
    if (kind != BOOT_TRIAL_NEW && (RCC->RSTSCKR & ResetRule::kIwdg) == 0u) {
        n = 0u;
    }
    if (n >= BOOT_TRIAL_STARTS) {
        return false;
    }
    PWR->CTLR |= PWR_CTLR_DBP;
    BKP->DATAR3 = (uint16_t)((kind == BOOT_TRIAL_NEW ? BOOT_TRIAL_NEW : BOOT_TRIAL_ANY) | (n + 1u));
    IWDG->CTLR  = 0xCCCCu;
    return true;
}

enum class Ck : uint8_t { Hse, Pll, Run };
Ck       s_ck;
uint32_t s_ckT0;

void ports(uint32_t pclk1, uint32_t pclk2)
{
    RCC->AHBPCENR |= RCC_DMA1EN;   /* bench 12-20: no record means no boot CRC check, which was the only place it was on */
    RCC->APB2PCENR |= RCC_AFIOEN | RCC_USART1EN;
    RCC->APB1PCENR |= 1u << 19;   /* UART4EN (RCC_APB1Periph_UART4) */
    AFIO->PCFR2 |= 1u << 16;   /* UART4 remap 0: TX PA5, RX PB5 (board_config CFG_AFIO_PCFR2_USART4_RM0) */
    pinIn(GPIOB, kDbgRx);
    pinCfg(GPIOA, kDbgTx, kAfPp);
    portOpen(s_dbg, UART4, DMA1_Channel8, DMA1_Channel1, 1u, pclk1, 115200u);   /* RM Table 11-5 */
    text(s_dbg, "\r\nLOADER 5: ");
    text(s_dbg, s_failed ? "firmware did not start" : s_request ? "update requested" : "no valid firmware");
    if (s_valid) {
        text(s_dbg, ", firmware valid");
    }
    if (pclk2 >= 16000000u) {   /* 1 Mbaud needs a divider of 16 or more: never from HSI 8 MHz */
        /* TX PA9 stays a low output (linkHeard turns it on); RX PA10 stays a floating input (100 k pull-down) */
        portOpen(s_link, USART1, DMA1_Channel5, DMA1_Channel4, 4u, pclk2, 1000000u);
        s_link.txOff = true;
        text(s_dbg, ", link 1 Mbaud\r\n");
    } else {
        text(s_dbg, ", no HSE: console only\r\n");
    }
    ready(s_dbg);   /* the link sends its READY when the H417 is first heard */
    s_lastFrameMs = ms();
}

void clockPoll()
{
    switch (s_ck) {
        case Ck::Hse:
            if ((RCC->CFGR0 & RCC_SWS) != 0u) {
                return;   /* still leaving the old clock */
            }
            if (RCC->CTLR & RCC_HSERDY) {
                RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_PLLSRC | RCC_PLLXTPRE | RCC_PLLMULL)) | RCC_PLLSRC_HSE | RCC_PLLMULL4;
                RCC->CTLR |= RCC_PLLON;
                s_ck = Ck::Pll;
            } else if (ms() - s_ckT0 > BOOT_HSE_MS) {
                RCC->CTLR &= ~RCC_HSEON;
                s_ck = Ck::Run;
                ports(8000000u, 8000000u);
            }
            return;
        case Ck::Pll:
            if ((RCC->CTLR & RCC_PLLRDY) == 0u) {
                if (ms() - s_ckT0 > 2u * BOOT_HSE_MS) {   /* no lock: as without a crystal, console only */
                    RCC->CTLR &= ~(RCC_PLLON | RCC_HSEON);
                    s_ck = Ck::Run;
                    ports(8000000u, 8000000u);
                }
                return;
            }
            ms();
            RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_SW | RCC_HPRE | RCC_PPRE1 | RCC_PPRE2)) | RCC_HPRE_DIV1 | RCC_PPRE1_DIV2 |
                         RCC_PPRE2_DIV1 | RCC_SW_PLL;   /* 100 MHz; flash clock SYSCLK / 2 = 50 MHz (RM SCKMOD, at most 60) */
            s_perMs = 100000000u / 8u / 1000u;
            if (s_light != 0u) {
                lightTune(100000000u);   /* PCLK1 is HCLK / 2, the timer runs at twice that */
            }
            s_hse   = true;
            s_ck    = Ck::Run;
            ports(50000000u, 100000000u);
            return;
        default: return;
    }
}

void enterUpdate()
{
    s_update = true;
    PWR->CTLR |= PWR_CTLR_DBP;
    BKP->DATAR3 = 0u;
    /* Clocks to plain HSI first, as the SDK's SystemInit: a reset from the debugger leaves its own PLL running
     * (bench 12-20: PLL on HSI / 2, HSE off), and PLL settings are ignored while it is on. Plain stores, no wait. */
    RCC->CTLR |= RCC_HSION;
    RCC->CFGR0 &= ~(RCC_SW | RCC_HPRE | RCC_PPRE1 | RCC_PPRE2 | RCC_ADCPRE | RCC_CFGR0_MCO);
    RCC->CTLR &= ~(RCC_HSEON | RCC_CSSON | RCC_PLLON);
    RCC->CTLR &= ~RCC_HSEBYP;
    RCC->CFGR0 &= ~(RCC_PLLSRC | RCC_PLLXTPRE | RCC_PLLMULL | RCC_USBPRE);
    SysTick->CTLR = 1u;   /* STE, HCLK / 8, count up */
    s_last        = *kStkCntL;
    RCC->CTLR |= RCC_HSEON;
    s_ckT0 = ms();
    s_ck   = Ck::Hse;
}

/* 24 V gone in the middle of an update of this firmware: after it the panel has none, and the main board, which holds the rest,
 * got no supply (emulator 12-28, 11 of 16 cuts). So the POWER key works here too: held for a moment, the main board comes on
 * and goes on with the update. Never by itself: after a power cut the unit stays off. */
bool s_powered;
void powerKey()
{
    static uint32_t since;
    static bool     down;
    if (s_valid || (GPIOA->INDR & (1u << kPwrKey)) == 0u) {   /* fw-rules: allow(cpu-gpio) one key level, the loader has no pin layer */
        down = false;
    } else if (!down) {
        down  = true;
        since = ms();
    } else if (ms() - since > 100u && !s_powered) {
        s_powered = true;
        pinOut(GPIOA, kPwrHold, true);
        /* and it stays on through the restart into the new firmware: the level saved as Pins::setPowerHold() does, and the flags of the
         * 24 V that came back cleared, or that restart would count as one by power-on (reset_rule.h) */
        PWR->CTLR |= PWR_CTLR_DBP;
        BKP->DATAR1    = (uint16_t)(0xA500u | 1u);   /* CFG_BKP_POWER_MAGIC, no backlight */
        RCC->RSTSCKR |= RCC_RMVF;
    }
}

void poll()
{
    if (!s_update) {   /* the boot check: CRC of the firmware the record names */
        if (s_op != Op::Check) {
            recordCache();
            const bool sane = recordSane();
            if (!sane) {
                enterUpdate();
                return;
            }
            s_op = Op::Check;
            crcStart(BOOT_APP_ADDR, record()->len);
            return;
        }
        if (!crcDone()) {
            return;
        }
        s_op    = Op::None;
        s_valid = !crcErr() && CRC->DATAR == record()->crc;
        if (s_valid && !s_request) {
            if (trialStart()) {
                startApp();
            }
            s_failed = true;
            s_valid  = false;   /* POWER works here then, and nothing starts it again but new firmware or a power cut */
        }
        enterUpdate();
        return;
    }
    if (s_ck != Ck::Run) {
        clockPoll();
        return;
    }
    const uint32_t now = ms();
    rx(s_dbg, now);
    rx(s_link, now);
    if (s_op != Op::None) {
        flashPoll();
        opStep();
    }
    pump(s_dbg);
    pump(s_link);
    linkSilent(now);
    /* ms() again, not now: a frame handled above is stamped later than now, and its age wrapped (12-28, screen dark) */
    if (s_light != 0u && ms() - s_lastFrameMs > BOOT_LIGHT_MS) {
        lightOff();
    }
    if (s_bootPending && txIdle(s_dbg) && txIdle(s_link)) {
        /* The unit is on: the flags of firmware that hung go. With the watchdog's among them and the RAM lost in a power cut, the firmware
         * takes this start for one after a cut and switches the unit off (Pins savedHold(), emulator 12-30). */
        if (GPIOA->OUTDR & (1u << kPwrHold)) {   /* fw-rules: allow(cpu-gpio) our own output level */
            RCC->RSTSCKR |= RCC_RMVF;
        }
        loaderTrap();   /* reset: the loader finds the record and starts the firmware */
    }
    powerKey();
    if (!s_bootPending && s_valid && s_op == Op::None && !s_started && ms() - s_lastFrameMs > BOOT_IDLE_MS) {
        text(s_dbg, "LOADER: idle, starting the firmware\r\n");
        s_bootPending = true;
    }
}

}  // namespace

void loaderMain()
{
    RCC->APB2PCENR |= RCC_IOPAEN | RCC_IOPBEN;
    RCC->APB1PCENR |= RCC_PWREN | RCC_BKPEN;

    /* same rule as board/Pins savedHold(). Flags are left for the firmware. */
    const bool     keep = ResetRule::keepsPower(RCC->RSTSCKR);
    const uint16_t h    = (uint16_t)BKP->DATAR1;
    pinOut(GPIOA, kPwrHold, keep && (h >> 8) == 0xA5u && (h & 1u));   /* CFG_BKP_POWER_MAGIC */
    if (keep && (h >> 8) == 0xA5u && (h & 1u)) {
        lightOn((h & 0xFFu) >> 1);   /* Pins::saveLight: lit before the restart, lit through it */
    }
    pinOut(GPIOA, kLedMcu, false);
    pinOut(GPIOB, kLedPwr, false);
    pinOut(GPIOA, kLinkTx, false);

    s_request = (BKP->DATAR3 & 0xFFFFu) == BOOT_REQ_MAGIC;
    for (;;) {
        poll();
    }
}
