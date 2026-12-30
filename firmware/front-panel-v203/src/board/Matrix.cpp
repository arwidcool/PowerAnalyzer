#include "board/Matrix.h"

#include <stdlib.h>
#include <initializer_list>

#include "board/Clock.h"
#include "board/KeyLeds.h"
#include "board/Link.h"
#include "board/Power.h"
#include "board/Sense.h"
#include "board_config.h"
#include "board_pins.h"
#include "key_scan.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Dma_v203.h"
#include "system/Fmt.h"
#include "system/Hal.h"

static_assert(CFG_KEY_ROWS == 5u && CFG_KEY_COLS == 5u, "kIds below is 5 x 5");
static_assert(PIN_KEY_COL1 == PB10 && PIN_KEY_COL5 == PB14, "columns are one GPIOB read from CFG_KEY_COL_SHIFT");
static_assert(PIN_PWR_KEY == PA0, "POWER key on EXTI0, port A");
static_assert(CFG_DMA_LED_CH == 2u && CFG_DMA_PROBE_CH == 3u, "TIM1_CH1 is DMA ch2, TIM1_CH2 is ch3 (RM Table 11-5)");
static_assert(PIN_LED_MCU == PA8 && PIN_LED_PWR == PB15, "LED data: TIM1 CH1 (PA8) and CH3N (PB15), default map");
static_assert(CFG_DMA_PWR_LED_CH == 6u, "TIM1_CH3 is DMA ch6 (RM Table 11-5)");
static_assert((CFG_KEY_EVENTS & (CFG_KEY_EVENTS - 1u)) == 0u, "event ring must be a power of 2");

namespace {

constexpr uint8_t  kLedCh   = CFG_DMA_LED_CH;
constexpr uint8_t  kProbeCh = CFG_DMA_PROBE_CH;
constexpr uint32_t kColMask = (1u << CFG_KEY_COLS) - 1u;
constexpr uint32_t kColLines = kColMask << CFG_KEY_COL_SHIFT;   /* EXTI lines 10-14 = PB10-PB14 */

/* DMA CFGR fields not in Dma_v203.h (RM 11.4): PSIZE 8-9, MSIZE 10-11 (1 = 16 bit, 2 = 32 bit). */
constexpr uint32_t kP32 = 2u << 8, kM32 = 2u << 10;
constexpr uint32_t kP16 = 1u << 8, kM16 = 1u << 10;
constexpr uint32_t kM8  = 0u << 10;

/* TIM1 output modes (CHCTLRx, low byte channel 1/3, high byte 2/4): 100 force low, 110 PWM1. Between frames both
 * LED outputs are forced low (data idle) and the timer stands. */
constexpr uint16_t kOcForceLow = 0x0040u;
constexpr uint16_t kOcPwm1     = 0x0060u;
constexpr uint16_t kOcPe       = 0x0008u;
constexpr uint16_t kCcerLeds   = TIM_CC1E | TIM_CC3NE;   /* CH1 on PA8, CH3N on PB15 (follows OC3REF). CH4 is ROW1: stays off */
constexpr uint8_t  kPwrCh      = CFG_DMA_PWR_LED_CH;

volatile bool     s_begun, s_inFrame;
volatile uint32_t s_frames;
uint32_t          s_frameAt;               /* micros() at the frame start */
volatile uint32_t s_longFrames;   /* over 1 ms: the DMA stood still, wrong colours */
volatile uint32_t s_frameUsMax, s_frameMaxMs;   /* longest frame since the start, and when: a short DMA stop shows here */
volatile uint32_t s_frameUs, s_pwrLeft;   /* last frame: length, POWER LED bytes not sent when it ended */

/* `ledprobe`: in the next frame DMA ch3 (TIM1_CH2) reads GPIOA or GPIOB INDR once per bit period at TIM1 count
 * s_probeAt, so the console shows the level each LED data pin really had (PA8 keys, PB15 POWER). */
constexpr uint8_t kProbeN = 32u;
volatile uint16_t s_probeAt;
volatile bool     s_probeB, s_probeDone;
volatile uint32_t s_probeLeft;
uint16_t          s_probe[kProbeN];
uint32_t          s_sink[2];   /* where a stale DMA request goes: ledIdle() */

/* Netlist 11-26b (research/B-netlist.md 2.1), ids from PANEL_LINK.md. Row r, column c. */
PA_COLD_DATA const uint8_t kIds[CFG_KEY_ROWS][CFG_KEY_COLS] = {
    {0u, 1u, 2u, 3u, 4u},                                /* ROW1: SOFT1..SOFT5 */
    {16u + 7u, 16u + 8u, 16u + 9u, 5u, 6u},              /* ROW2: 7 8 9 SIDE1 SIDE2 */
    {16u + 4u, 16u + 5u, 16u + 6u, 7u, 8u},              /* ROW3: 4 5 6 SIDE3 ENC push */
    {16u + 1u, 16u + 2u, 16u + 3u, 9u, CFG_KEY_NONE},    /* ROW4: 1 2 3 OUTPUT spare */
    {10u, 16u + 0u, 11u, 12u, CFG_KEY_NONE},             /* ROW5: . 0 DEL ENTER spare */
};

PwrKeyLogic       s_pwr;
uint16_t          s_ev[CFG_KEY_EVENTS];     /* kind << 8 | id; written by the interrupts (one level), read by task() */
volatile uint32_t s_wr, s_rd;
volatile uint32_t s_dropped, s_ticks;
volatile uint32_t s_pwrEdges;
volatile uint32_t s_stale;   /* old DMA requests taken out before a scan started */

void push(uint8_t id, uint8_t kind)   /* interrupts only */
{
    if (s_wr - s_rd >= CFG_KEY_EVENTS) {
        s_dropped++;
        return;
    }
    s_ev[s_wr & (CFG_KEY_EVENTS - 1u)] = (uint16_t)((kind << 8) | id);
    s_wr++;
}

constexpr uint8_t kRows[CFG_KEY_ROWS] = {PIN_KEY_ROW1, PIN_KEY_ROW2, PIN_KEY_ROW3, PIN_KEY_ROW4, PIN_KEY_ROW5};

/* fw-rules: allow(cpu-gpio) owner 12-27: the keys without timer and DMA, read once at an edge and once a millisecond */
uint8_t colsLow() { return (uint8_t)((~GPIOB->INDR >> CFG_KEY_COL_SHIFT) & kColMask); }

volatile uint16_t s_pokes;   /* `keypoke` */
volatile uint8_t  s_pokeCol;

/* PB10-PB14: input with pull-up (CNF 10) or floating (CNF 01), one write. The output level stays high for the pull-up. */
void colsPull(bool on)
{
    constexpr uint32_t sh = (CFG_KEY_COL_SHIFT - 8u) * 4u;
    const uint32_t     mask = (0xFFFFFu & ~(s_pokes != 0u ? 0xFu << (4u * s_pokeCol) : 0u)) << sh;
    /* fw-rules: allow(cpu-gpio) owner 12-27: the keys without timer and DMA */
    GPIOB->CFGHR = (GPIOB->CFGHR & ~mask) | (((on ? 0x88888u : 0x44444u) << sh) & mask);
}

/* The light under each key, chain order from the PCB (12-27 [V]: SIDE1-3, SOFT5-1, 9 8 7, 6 5 4, 3 2 1, DEL 0 ., ENTER x 3, OUTPUT). */
constexpr uint8_t kNoLed = 0xFEu, kEnterLed = 20u;
const uint8_t     kLedOf[CFG_KEY_ROWS][CFG_KEY_COLS] = {
    {7u, 6u, 5u, 4u, 3u}, {10u, 9u, 8u, 0u, 1u}, {13u, 12u, 11u, 2u, kNoLed}, {16u, 15u, 14u, 23u, kNoLed}, {19u, 18u, 17u, kEnterLed, kNoLed},
};
volatile uint32_t s_touched;   /* `keylight`: keys whose light just came on, bit row * 5 + column; task() prints them */

/* `keylight`: contact on these columns of row r, before anything decides whether it is a key. */
void contact(uint8_t r, uint8_t cols, uint32_t ms)
{
    if (cols == 0u || KeyLeds::shows() != KeyLeds::Contact) {
        return;
    }
    for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
        if (((cols >> c) & 1u) == 0u || !KeyLeds::touch(kLedOf[r][c], ms)) {
            continue;
        }
        s_touched |= 1u << (r * CFG_KEY_COLS + c);
        if (kLedOf[r][c] == kEnterLed) {
            (void)KeyLeds::touch(kEnterLed + 1u, ms);
            (void)KeyLeds::touch(kEnterLed + 2u, ms);
        }
    }
}

/* The pins and the clock of a look (key_scan.h). */
struct Lines {
    static void rest()   /* no row on, each at its pull-up: a line left at 0 V would dip a column when its key touches */
    {
        for (const uint8_t p : kRows) {
            pinMode(p, INPUT_PULLUP);
        }
    }
    static void letGo()
    {
        for (const uint8_t p : kRows) {
            pinMode(p, INPUT);
        }
    }
    static void drive(uint8_t r)
    {
        digitalWrite(kRows[r], LOW);
        pinMode(kRows[r], OUTPUT_OPEN_DRAIN);
    }
    static void     pull(bool on) { colsPull(on); }
    static uint8_t  low() { return colsLow(); }
    static uint32_t edge() { return EXTI->INTFR & kColLines; }
    static void     edges(bool open)
    {
        if (open) {
            EXTI->INTFR = kColLines;   /* the ones the look made itself */
            EXTI->INTENR |= kColLines;
        } else {
            EXTI->INTENR &= ~kColLines;
        }
    }
    static void group(uint8_t n, bool sense) { Sense::group(n, sense); }
};
Lines          s_lines;
KeyScan<Lines> s_scan;

volatile uint32_t s_lit;                       /* lights of the keys that are down */
volatile uint32_t s_ended, s_tried, s_bad;     /* `keytest`, bit row * 5 + column: just let go; pressed so far; the last press was not clean */

uint32_t lightsOf(uint8_t r, uint8_t c)
{
    const uint8_t l = kLedOf[r][c];
    return l == kNoLed ? 0u : l == kEnterLed ? 7u << kEnterLed : 1u << l;
}

void pushKey(uint8_t r, uint8_t c, uint8_t kind)
{
    const uint8_t k = (uint8_t)(r * CFG_KEY_COLS + c);
    if (kind == KeyLogic::Down) {
        s_lit |= lightsOf(r, c);
    } else if (kind == KeyLogic::Up) {
        s_lit &= ~lightsOf(r, c);
        if (s_scan.testing) {
            s_ended |= 1u << k;
            s_tried |= 1u << k;
            s_bad = s_scan.q[k].clean() ? s_bad & ~(1u << k) : s_bad | (1u << k);
        }
    }
    if (kIds[r][c] != CFG_KEY_NONE) {
        push(kIds[r][c], kind);
    }
}

PA_COLD_DATA const char *const kNames[] = {
    "SOFT1", "SOFT2", "SOFT3", "SOFT4", "SOFT5", "SIDE1", "SIDE2", "SIDE3", "ENC", "OUTPUT", ".", "DEL", "ENTER",
};
constexpr uint8_t kNamed = sizeof(kNames) / sizeof(kNames[0]);
PA_COLD_DATA const char *const kDigits[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
PA_COLD_DATA const char *const kKinds[]  = {"", "down", "up", "long", "repeat"};

uint32_t timClockHz()   /* APB2 timer clock: PCLK2, doubled when APB2 is divided (RM, RCC clock tree) */
{
    const uint32_t p = Clock::pclk2Hz();
    return p == Clock::hclkHz() ? p : 2u * p;
}

/* TIM1 stands, both LED outputs forced low, no request left in the DMA: a frame whose end interrupt runs late leaves a CC1 request
 * waiting (ch6 the same: FP.23), `ledprobe` a CC2 one, and the channel would take it the moment the next frame enables it. */
void ledIdle()
{
    TIM1->CTLR1     = 0u;
    TIM1->DMAINTENR = 0u;
    TIM1->CHCTLR1   = (uint16_t)(kOcForceLow);   /* OC1 forced low, OC2 frozen compare */
    TIM1->CHCTLR2   = (uint16_t)(kOcForceLow);   /* OC3 forced low */
    TIM1->INTFR     = 0u;
    for (const uint8_t n : {kLedCh, kProbeCh, kPwrCh}) {
        DMA_Channel_TypeDef *d = Dma::ch(n);
        d->CFGR                = 0u;
        d->PADDR               = (uint32_t)(uintptr_t)&s_sink[0];
        d->MADDR               = (uint32_t)(uintptr_t)&s_sink[1];
        d->CNTR                = 1u;
        d->CFGR                = Dma::kDir | Dma::kPlHigh | kP32 | kM32 | Dma::kEn;
    }
    TIM1->DMAINTENR = TIM_CC1DE | TIM_CC2DE | TIM_CC3DE;
    (void)TIM1->DMAINTENR;   /* read back: the enable has reached the timer */
    (void)TIM1->INTFR;
    for (const uint8_t n : {kLedCh, kProbeCh, kPwrCh}) {
        if (Dma::ch(n)->CNTR == 0u) {
            s_stale++;
        }
    }
    TIM1->DMAINTENR = 0u;
    Dma::stop(kLedCh);
    Dma::stop(kProbeCh);
    Dma::stop(kPwrCh);
    DMA1->INTFCR = Dma::all(kLedCh) | Dma::all(kProbeCh) | Dma::all(kPwrCh);
}

/* An LED frame: TIM1 at 800 kHz PWM, DMA ch2 feeds CH1 (key LEDs) and ch6 feeds CH3 (POWER LED) one compare value
 * per bit; the buffers end in two 0 periods so the line is low when ch2 completes. */
void startFrame(const uint8_t *keys, uint16_t nKeys, const uint8_t *pwr, uint16_t nPwr)
{
    s_inFrame = true;   /* TIM1 stands and its DMA is empty since ledIdle() */

    TIM1->ATRLR   = (uint16_t)(timClockHz() / CFG_LED_BIT_HZ - 1u);
    TIM1->CH1CVR  = 0u;
    TIM1->CH3CVR  = 0u;
    TIM1->CHCTLR1 = (uint16_t)(kOcPwm1 | kOcPe);
    TIM1->CHCTLR2 = (uint16_t)(kOcPwm1 | kOcPe);
    TIM1->CNT     = 0u;
    TIM1->SWEVGR  = TIM_UG;                                  /* compare 0 into both: low first period */

    /* The flags before TCIE goes on: one left set would end the frame at once (bench 12-20: no LED lit). */
    DMA1->INTFCR            = Dma::all(kLedCh) | Dma::all(kPwrCh);
    DMA_Channel_TypeDef *kc = Dma::ch(kLedCh);
    kc->CFGR                = 0u;
    kc->PADDR               = (uint32_t)(uintptr_t)&TIM1->CH1CVR;
    kc->MADDR               = (uint32_t)(uintptr_t)keys;
    kc->CNTR                = nKeys;
    kc->CFGR                = Dma::kMinc | Dma::kDir | Dma::kPlHigh | kP16 | kM8 | Dma::kTcie;
    DMA_Channel_TypeDef *pc = Dma::ch(kPwrCh);
    pc->CFGR                = 0u;
    pc->PADDR               = (uint32_t)(uintptr_t)&TIM1->CH3CVR;
    pc->MADDR               = (uint32_t)(uintptr_t)pwr;
    pc->CNTR                = nPwr;
    pc->CFGR                = Dma::kMinc | Dma::kDir | Dma::kPlHigh | kP16 | kM8;
    kc->CFGR |= Dma::kEn;
    pc->CFGR |= Dma::kEn;
    uint16_t dmaReq = TIM_CC1DE | TIM_CC3DE;
    if (s_probeAt != 0u) {
        TIM1->CH2CVR            = s_probeAt;   /* OC2 frozen (CHCTLR1 above): compare event only */
        DMA1->INTFCR            = Dma::all(kProbeCh);
        DMA_Channel_TypeDef *qc = Dma::ch(kProbeCh);
        qc->CFGR                = 0u;
        qc->PADDR               = (uint32_t)(uintptr_t)(s_probeB ? &GPIOB->INDR : &GPIOA->INDR);
        qc->MADDR               = (uint32_t)(uintptr_t)s_probe;
        qc->CNTR                = kProbeN;
        qc->CFGR                = Dma::kMinc | Dma::kPlHigh | kP16 | kM16 | Dma::kEn;
        dmaReq |= TIM_CC2DE;
    }
    TIM1->INTFR     = 0u;
    TIM1->DMAINTENR = dmaReq;
    s_frameAt       = micros();
    TIM1->CTLR1     = TIM_CEN;
}

}  // namespace

/* A SOFT key's column fell while ROW1 is on: look at once whether it is a contact. */
extern "C" void EXTI15_10_IRQHandler(void) PA_IRQ;
extern "C" void EXTI15_10_IRQHandler(void) { s_scan.edge(s_lines); }

/* `keypoke`: the column of a SOFT key pulled to 0 by the chip as its contact does, 1 ms on, 9 ms off, no finger near it: do the lights
 * mind the line itself (12-27: rows of them go dark at SOFT2 and SOFT3 only)? The key does not count meanwhile. */
void poke(uint32_t ms)
{
    if (s_pokes == 0u) {
        return;
    }
    const uint32_t sh = (CFG_KEY_COL_SHIFT + s_pokeCol - 8u) * 4u;
    const uint8_t  at = (uint8_t)(ms % 10u);
    if (at == 0u) {
        /* fw-rules: allow(cpu-gpio) owner 12-27: a test of the key line, open-drain at full speed, edge like a contact */
        GPIOB->BCR = 1u << (CFG_KEY_COL_SHIFT + s_pokeCol);
        /* fw-rules: allow(cpu-gpio) the same */
        GPIOB->CFGHR = (GPIOB->CFGHR & ~(0xFu << sh)) | (0x7u << sh);
    } else if (at == 1u) {
        /* fw-rules: allow(cpu-gpio) back to the input with pull-up */
        GPIOB->BSHR = 1u << (CFG_KEY_COL_SHIFT + s_pokeCol);
        /* fw-rules: allow(cpu-gpio) the same */
        GPIOB->CFGHR = (GPIOB->CFGHR & ~(0xFu << sh)) | (0x8u << sh);
        s_pokes      = (uint16_t)(s_pokes - 1u);
        if (s_pokes == 0u) {
            s_scan.keys.dead = (uint8_t)(s_scan.keys.dead & ~(1u << s_pokeCol));
        }
    }
}

/* Tick interrupt, every millisecond: the key times, then the next row. The looks need the ADC: nothing before its calibration is through. */
void Matrix::tick()
{
    if (!s_begun || !Sense::ready()) {
        return;
    }
    const uint32_t ms = millis();
    s_ticks++;
    poke(ms);
    s_scan.tick(s_lines, ms, pushKey);
}

/* ADC interrupt: the time of this step is over. */
void Matrix::groupDone()
{
    s_scan.done(s_lines, millis(), pushKey, [](uint8_t r, uint8_t cols) { contact(r, cols, millis()); });
}

/* Tick interrupt, last: a light frame when one is due. */
void Matrix::lights()
{
    const uint8_t *keys, *pwr;
    uint16_t       nKeys, nPwr;
    KeyLeds::pressed(Power::on() ? s_lit : 0u);
    if (s_begun && !s_inFrame && KeyLeds::frameDue(millis(), keys, nKeys, pwr, nPwr)) {
        startFrame(keys, nKeys, pwr, nPwr);
    }
}

/* The key LED data has gone out (the line is low). */
extern "C" void DMA1_Channel2_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel2_IRQHandler(void)
{
    DMA1->INTFCR    = Dma::all(kLedCh);
    TIM1->CTLR1     = 0u;
    TIM1->DMAINTENR = 0u;
    s_frameUs       = micros() - s_frameAt;
    if (s_frameUs > s_frameUsMax) {
        s_frameUsMax = s_frameUs;
        s_frameMaxMs = millis();
    }
    if (s_frameUs > 1000u) {
        s_longFrames++;
    }
    s_pwrLeft       = Dma::ch(kPwrCh)->CNTR;
    if (s_probeAt != 0u) {
        s_probeLeft = Dma::ch(kProbeCh)->CNTR;
        s_probeAt   = 0u;
        s_probeDone = true;
    }
    ledIdle();
    s_inFrame = false;
    s_frames++;
}

/* POWER key edge, up or down: task() reads the level once the edges have stopped. */
extern "C" void EXTI0_IRQHandler(void) PA_IRQ;
extern "C" void EXTI0_IRQHandler(void)
{
    EXTI->INTFR = 1u;
    s_pwrEdges++;
    s_pwr.onEdge(millis());
}

const char *Matrix::name(uint8_t id)
{
    if (id < kNamed) {
        return kNames[id];
    }
    if (id == CFG_KEY_POWER_ID) {
        return "POWER";
    }
    if (id >= 16u && id <= 16u + 9u) {
        return kDigits[id - 16u];
    }
    return "?";
}

/* Rows are released and columns pulled up (rung `pins safe`), so a column that reads low is shorted: a held key alone cannot pull it. That
 * column is left out and reported by verify(); the other keys, the POWER key and the lights start all the same. */
PA_COLD Ladder::Status Matrix::begin()
{
    const uint8_t cols[CFG_KEY_COLS] = {PIN_KEY_COL1, PIN_KEY_COL2, PIN_KEY_COL3, PIN_KEY_COL4, PIN_KEY_COL5};
    for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
        const bool l = digitalRead(cols[c]) == LOW;
        s_scan.keys.dead  = (uint8_t)(s_scan.keys.dead | (l ? 1u << c : 0u));
    }

    /* SOFT keys: falling edges of PB10-PB14 on EXTI10-14, opened by the first look */
    s_lines.rest();
    s_scan.next = 1u;
    AFIO->EXTICR[2] = (AFIO->EXTICR[2] & ~0xFF00u) | 0x1100u;   /* EXTI10, 11 = port B */
    AFIO->EXTICR[3] = (AFIO->EXTICR[3] & ~0x0FFFu) | 0x0111u;   /* EXTI12, 13, 14 = port B */
    EXTI->FTENR |= kColLines;
    NVIC_EnableIRQ(EXTI15_10_IRQn);

    /* POWER key: EXTI0 on PA0, both edges */
    s_pwr.down = digitalRead(PIN_PWR_KEY) == HIGH;   /* held at power-on: not a press */
    s_pwr.longSent = true;
    AFIO->EXTICR[0] &= ~0xFu;   /* EXTI0 = port A */
    EXTI->RTENR |= 1u;
    EXTI->FTENR |= 1u;
    EXTI->INTFR = 1u;
    EXTI->INTENR |= 1u;
    NVIC_EnableIRQ(EXTI0_IRQn);
    s_pwr.onEdge(millis());   /* one read from task(): an edge before the interrupt was on is not lost */

    /* TIM1 drives both LED data pins, forced low between frames. MOE on, no break, no other output: CH1N/CH2N/CH4 and CH2/CH3 land on
     * matrix, link and ROW1 pins (FIRMWARE-LIST). */
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1, ENABLE);
    TIM1->CTLR1     = 0u;
    TIM1->DMAINTENR = 0u;
    TIM1->PSC       = 0u;
    TIM1->RPTCR     = 0u;
    TIM1->CCER      = kCcerLeds;
    TIM1->BDTR      = TIM_MOE;
    pinAlternate(PIN_LED_MCU, true);
    pinAlternate(PIN_LED_PWR, true);
    ledIdle();
    NVIC_EnableIRQ(DMA1_Channel2_IRQn);
    s_begun = true;
    return Ladder::OK;
}

/* Reads the hardware back: the edge lines open between the looks only, only the LED outputs on. */
PA_COLD Ladder::Status Matrix::verify(char *detail, size_t n)
{
    const uint32_t g    = Hal::irqDisable();   /* one consistent look */
    const uint32_t in   = EXTI->INTENR & kColLines, fall = EXTI->FTENR & kColLines;
    const bool     open = in == (s_scan.phase == KeyScan<Lines>::Rest ? kColLines : 0u) && fall == kColLines;
    const bool     tim  = TIM1->CCER == kCcerLeds;
    Hal::irqRestore(g);
    if (!open || !tim) {
        Fmt::format(detail, n, "EXTI INTENR 0x%05lx FTENR 0x%05lx, TIM1 CCER 0x%04x", (unsigned long)in, (unsigned long)fall,
                    (unsigned)TIM1->CCER);
        return Ladder::FAIL;
    }
    if (s_scan.keys.dead != 0u) {
        Fmt::format(detail, n, "column bits 0x%02x shorted low, left out", (unsigned)s_scan.keys.dead);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "every contact looked at twice, SOFT keys by EXTI10-14");
    return Ladder::OK;
}

bool Matrix::take(uint8_t &id, uint8_t &kind)
{
    if (s_rd == s_wr) {
        return false;
    }
    const uint16_t e = s_ev[s_rd & (CFG_KEY_EVENTS - 1u)];
    s_rd++;
    id   = (uint8_t)(e & 0xFFu);
    kind = (uint8_t)(e >> 8);
    return true;
}

bool Matrix::framing() { return s_inFrame; }

/* `keytest`: how the last press of key k was. */
PA_COLD static void quality(uint8_t k)
{
    const KeyQuality q  = s_scan.q[k];
    const char      *nm = Matrix::name(kIds[k / CFG_KEY_COLS][k % CFG_KEY_COLS]);
    if (q.clean()) {
        Debug::line("TEST ", "%-6s clean", nm);
    } else {
        Debug::line("TEST ", "%-6s contact %lu %%, firm %lu %%, %u breaks, longest %u ms", nm, (unsigned long)q.contactPct(),
                    (unsigned long)q.firmPct(), (unsigned)q.breaks, (unsigned)q.gapMs);
    }
}

/* Every event goes to the link and to the console. */
void Matrix::task()
{
    /* POWER goes to the H417 as a POWER frame, from Power. The level is read once, after the last edge. */
    s_pwr.task([] { return millis(); }, [] { return digitalRead(PIN_PWR_KEY) == HIGH; },
               [](uint8_t kind) {
                   Power::key(kind, millis());
                   Debug::line("KEY  ", "%-6s id %2u  %s", name(CFG_KEY_POWER_ID), (unsigned)CFG_KEY_POWER_ID, kKinds[kind]);
               });
    if (s_touched != 0u) {
        const uint32_t g = Hal::irqDisable();
        const uint32_t t = s_touched;
        s_touched        = 0u;
        Hal::irqRestore(g);
        for (uint8_t k = 0u; k < CFG_KEY_ROWS * CFG_KEY_COLS; k++) {
            if ((t >> k) & 1u) {
                Debug::line("TOUCH", "%s", name(kIds[k / CFG_KEY_COLS][k % CFG_KEY_COLS]));
            }
        }
    }
    if (s_ended != 0u) {
        const uint32_t g = Hal::irqDisable();
        const uint32_t t = s_ended;
        s_ended          = 0u;
        Hal::irqRestore(g);
        for (uint8_t k = 0u; k < KeyLogic::kKeys; k++) {
            if ((t >> k) & 1u) {
                quality(k);
            }
        }
    }
    uint8_t id, kind;
    while (take(id, kind)) {
        if (Link::programming()) {
            continue;
        }
        Link::key(id, kind);
        Debug::line("KEY  ", "%-6s id %2u  %s", name(id), (unsigned)id, kKinds[kind]);
    }
}

PA_COLD static void cmdKeys(uint8_t, char **)
{
    Debug::printf("  ticks %lu  looks %lu  by an edge %lu  late %lu  3 keys %lu\r\n", (unsigned long)s_ticks, (unsigned long)s_scan.looks,
                  (unsigned long)s_scan.starts, (unsigned long)s_scan.stuck, (unsigned long)s_scan.keys.ghosts);
    Debug::printf("  low with no row on, column 1 to 5: %lu %lu %lu %lu %lu\r\n", (unsigned long)s_scan.charged[0], (unsigned long)s_scan.charged[1],
                  (unsigned long)s_scan.charged[2], (unsigned long)s_scan.charged[3], (unsigned long)s_scan.charged[4]);
    Debug::printf("  dropped %lu  events %lu  POWER %s (edges %lu)  LED frames %lu\r\n", (unsigned long)s_dropped, (unsigned long)s_wr,
                  s_pwr.down ? "down" : "up", (unsigned long)s_pwrEdges, (unsigned long)s_frames);
    Debug::printf("  one contact, no press:");
    for (uint8_t k = 0u; k < KeyLogic::kKeys; k++) {
        if (s_scan.keys.refused[k] != 0u) {
            Debug::printf(" %s %u", Matrix::name(kIds[k / CFG_KEY_COLS][k % CFG_KEY_COLS]), (unsigned)s_scan.keys.refused[k]);
        }
    }
    Debug::printf("\r\n");
    Debug::printf("  last LED frame %lu us (key bits 578 x 1.25 us = 722)  POWER LED bytes left %lu of 27\r\n",
                  (unsigned long)s_frameUs, (unsigned long)s_pwrLeft);
    Debug::printf("  longest LED frame %lu us at %lu ms\r\n", (unsigned long)s_frameUsMax, (unsigned long)s_frameMaxMs);
    Debug::printf("  stale DMA requests %lu  LED frames over 1 ms %lu\r\n", (unsigned long)s_stale, (unsigned long)s_longFrames);
    for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
        Debug::printf("  ROW%u ", (unsigned)(r + 1u));
        for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
            const uint8_t id = kIds[r][c];
            Debug::printf(" %-6s%c", id == CFG_KEY_NONE ? "-" : Matrix::name(id), (s_scan.keys.stable[r] >> c) & 1u ? '*' : ' ');
        }
        Debug::printf("\r\n");
    }
}

/* ledprobe <count> a|b   arm: next LED frame samples GPIOA (PA8 keys) or GPIOB (PB15 POWER) at that TIM1 count
 * ledprobe                show the samples: one level per bit period, period 0 first */
PA_COLD static void cmdProbe(uint8_t argc, char **argv)
{
    if (argc >= 3) {
        const uint32_t at = strtoul(argv[1], nullptr, 10);
        if (at == 0u || at > 124u) {
            Debug::printf("  count 1-124\r\n");
            return;
        }
        s_probeDone = false;
        s_probeB    = argv[2][0] == 'b';
        s_probeAt   = (uint16_t)at;
        Debug::printf("  armed: count %lu, port %c; send any led command for a frame\r\n", (unsigned long)at,
                      s_probeB ? 'B' : 'A');
        return;
    }
    if (!s_probeDone) {
        Debug::printf("  no samples yet\r\n");
        return;
    }
    const uint8_t bit = s_probeB ? 15u : 8u;
    Debug::printf("  %s, %lu of %u not taken:", s_probeB ? "PB15" : "PA8", (unsigned long)s_probeLeft, (unsigned)kProbeN);
    for (uint8_t i = 0u; i < kProbeN; i++) {
        Debug::printf("%s%u", (i % 8u) == 1u ? " " : "", (unsigned)((s_probe[i] >> bit) & 1u));
    }
    Debug::printf("\r\n");
}

PA_COLD static void cmdLight(uint8_t argc, char **argv)
{
    if (argc >= 2) {
        KeyLeds::show(argv[1][0] == '1' ? KeyLeds::Contact : argv[1][0] == '2' ? KeyLeds::All : KeyLeds::Pressed);
    }
    static const char *const kShow[] = {"glow, brighter while pressed", "orange at any contact", "all, in the theme"};
    Debug::printf("  key lights: %s\r\n", kShow[KeyLeds::shows()]);
}

PA_COLD static void names(const char *what, uint32_t mask)
{
    Debug::printf("  %s:", what);
    for (uint8_t k = 0u; k < KeyLogic::kKeys; k++) {
        const uint8_t id = kIds[k / CFG_KEY_COLS][k % CFG_KEY_COLS];
        if (((mask >> k) & 1u) != 0u && id != CFG_KEY_NONE) {
            Debug::printf(" %s", Matrix::name(id));
        }
    }
    Debug::printf("\r\n");
}

PA_COLD static void cmdTest(uint8_t argc, char **argv)
{
    if (argc >= 2 && argv[1][0] == '1') {
        const uint32_t g = Hal::irqDisable();
        s_ended = s_tried = s_bad = 0u;
        s_scan.testing   = true;
        Hal::irqRestore(g);
        Debug::printf("  press every key, about 1 s each\r\n");
        return;
    }
    const uint32_t tried = s_tried, bad = s_bad;
    names("not pressed yet", ~tried);
    if (bad == 0u) {
        Debug::printf("  the others are clean\r\n");
    }
    for (uint8_t k = 0u; k < KeyLogic::kKeys; k++) {
        if ((bad >> k) & 1u) {
            quality(k);
        }
    }
    if (argc >= 2) {
        s_scan.testing = false;
    }
}

PA_COLD static void cmdPoke(uint8_t argc, char **argv)
{
    const uint32_t k = argc >= 2 ? strtoul(argv[1], nullptr, 10) : 0u, n = argc >= 3 ? strtoul(argv[2], nullptr, 10) : 1u;
    if (k < 1u || k > CFG_KEY_COLS || n < 1u || n > 1000u || s_pokes != 0u) {
        Debug::printf("  keypoke <1-5> [times]: pulls the line of SOFT1-5 as a touch does, 10 ms apart%s\r\n", s_pokes != 0u ? ", running" : "");
        return;
    }
    const uint32_t g = Hal::irqDisable();
    s_pokeCol        = (uint8_t)(k - 1u);
    s_scan.keys.dead      = (uint8_t)(s_scan.keys.dead | (1u << s_pokeCol));
    s_pokes          = (uint16_t)n;
    Hal::irqRestore(g);
    Debug::printf("  SOFT%lu line, %lu times\r\n", (unsigned long)k, (unsigned long)n);
}

PA_COLD_DATA const Console::Cmd Matrix::cmds[] = {
    {"keylight", "keylight 0: a key is lit while pressed; 1: orange at any contact; 2: all lit", cmdLight},
    {"keytest", "keytest 1: the contact of every press; keytest: keys not clean; keytest 0: end", cmdTest},
    {"keypoke", "keypoke <1-5> [times]: pulls the line of a SOFT key as a touch does, no finger", cmdPoke},
    {"keys", "keys: counts, keys down (*), POWER", cmdKeys},
    {"ledprobe", "ledprobe <count> a|b arms a pin readback of the next LED frame; ledprobe shows it", cmdProbe},
};
const uint8_t Matrix::kCmdCount = sizeof(Matrix::cmds) / sizeof(Matrix::cmds[0]);
