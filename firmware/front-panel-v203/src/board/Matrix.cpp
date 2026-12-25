#include "board/Matrix.h"

#include <stdlib.h>
#include <initializer_list>

#include "board/Clock.h"
#include "board/KeyLeds.h"
#include "board/Link.h"
#include "board/Power.h"
#include "board_config.h"
#include "board_pins.h"
#include "key_logic.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Dma_v203.h"
#include "system/Fmt.h"
#include "system/Hal.h"

static_assert(CFG_KEY_ROWS == 5u && CFG_KEY_COLS == 5u, "kIds and the step table below are 5 x 5");
static_assert(PIN_KEY_COL1 == PB10 && PIN_KEY_COL5 == PB14, "columns are one GPIOB read from CFG_KEY_COL_SHIFT");
static_assert(PIN_KEY_ROW1 == PA11, "ROW1 is the GPIOA row held low; ROW2-5 are on GPIOB");
static_assert(PIN_PWR_KEY == PA0, "POWER key on EXTI0, port A");
static_assert(CFG_DMA_KEY_ROWS_CH == 2u && CFG_DMA_KEY_COLS_CH == 3u, "TIM1_CH1 is DMA ch2, TIM1_CH2 is ch3 (RM Table 11-5)");
static_assert(PIN_LED_MCU == PA8 && PIN_LED_PWR == PB15, "LED data: TIM1 CH1 (PA8) and CH3N (PB15), default map");
static_assert(CFG_DMA_PWR_LED_CH == 6u, "TIM1_CH3 is DMA ch6 (RM Table 11-5)");
static_assert((CFG_KEY_EVENTS & (CFG_KEY_EVENTS - 1u)) == 0u, "event ring must be a power of 2");

namespace {

constexpr uint8_t  kSteps   = CFG_KEY_ROWS;   /* step 0: no GPIOB row (SOFT keys via ROW1), 1-4: ROW2-ROW5 */
constexpr uint32_t kColMask = (1u << CFG_KEY_COLS) - 1u;
constexpr uint8_t  kRowCh   = CFG_DMA_KEY_ROWS_CH;
constexpr uint8_t  kColCh   = CFG_DMA_KEY_COLS_CH;

/* DMA CFGR fields not in Dma_v203.h (RM 11.4): HTIE bit 2, PSIZE 8-9, MSIZE 10-11 (1 = 16 bit, 2 = 32 bit). */
constexpr uint32_t kHtie = 1u << 2;
constexpr uint32_t kP32 = 2u << 8, kM32 = 2u << 10;
constexpr uint32_t kP16 = 1u << 8, kM16 = 1u << 10;
inline uint32_t    htif(uint8_t n) { return 4u << ((n - 1u) * 4u); }
constexpr uint32_t kM8  = 0u << 10;

/* TIM1 output modes (CHCTLRx, low byte channel 1/3, high byte 2/4): 100 force low, 110 PWM1. Between frames both
 * LED outputs are forced low (data idle); the compares keep firing the scan DMA requests. */
constexpr uint16_t kOcForceLow = 0x0040u;
constexpr uint16_t kOcPwm1     = 0x0060u;
constexpr uint16_t kOcPe       = 0x0008u;
constexpr uint16_t kOc4Pwm2    = 0x7000u;   /* OC4M 111, CC4E stays 0: CH4 is PA11 (ROW1), no output */
constexpr uint16_t kCcerLeds   = TIM_CC1E | TIM_CC3NE | TIM_CC4E;   /* CH1 on PA8, CH3N on PB15 (follows OC3REF).
 * CC4E: the ADC trigger needs it [bench 12-20: no group with it off]. CH4 is PA11 (ROW1), a GPIO output, so the
 * timer output never reaches the pin (no AF mode on it). */
constexpr uint8_t  kPwrCh      = CFG_DMA_PWR_LED_CH;

volatile bool     s_inFrame;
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
uint32_t          s_sink[2];   /* where a stale DMA request goes: scanMode() */

/* Netlist 11-26b (research/B-netlist.md 2.1), ids from PANEL_LINK.md. Row r, column c. */
PA_COLD_DATA const uint8_t kIds[CFG_KEY_ROWS][CFG_KEY_COLS] = {
    {0u, 1u, 2u, 3u, 4u},                                /* ROW1: SOFT1..SOFT5 */
    {16u + 7u, 16u + 8u, 16u + 9u, 5u, 6u},              /* ROW2: 7 8 9 SIDE1 SIDE2 */
    {16u + 4u, 16u + 5u, 16u + 6u, 7u, 8u},              /* ROW3: 4 5 6 SIDE3 ENC push */
    {16u + 1u, 16u + 2u, 16u + 3u, 9u, CFG_KEY_NONE},    /* ROW4: 1 2 3 OUTPUT spare */
    {10u, 16u + 0u, 11u, 12u, CFG_KEY_NONE},             /* ROW5: . 0 DEL ENTER spare */
};

/* GPIOB BSHR word per step, written by DMA at TIM1 CC1, the start of each step. Entry k is step k. */
uint32_t          s_rowTab[kSteps];
volatile uint16_t s_cols[2u * kSteps];   /* GPIOB INDR per step, by DMA at TIM1 CC2; one scan per half */

KeyLogic          s_keys;                   /* debounce, long press, repeat: include/key_logic.h */
PwrKeyLogic       s_pwr;
uint16_t          s_ev[CFG_KEY_EVENTS];     /* kind << 8 | id; written by the DMA interrupt, read by task() */
volatile uint32_t s_wr, s_rd;
volatile uint32_t s_dropped, s_scans;
volatile uint32_t s_pwrEdges;
volatile uint32_t s_stale;   /* old DMA requests taken out before a scan started */
volatile uint32_t s_slips;   /* scans thrown away because the rows were not in step with the columns */

void push(uint8_t id, uint8_t kind)   /* DMA interrupt only */
{
    if (s_wr - s_rd >= CFG_KEY_EVENTS) {
        s_dropped++;
        return;
    }
    s_ev[s_wr & (CFG_KEY_EVENTS - 1u)] = (uint16_t)((kind << 8) | id);
    s_wr++;
}

uint8_t down(uint16_t indr) { return (uint8_t)((~(uint32_t)indr >> CFG_KEY_COL_SHIFT) & kColMask); }

/* A whole scan has landed (5 column reads). */
void scanDone(const volatile uint16_t *s, uint32_t ms)
{
    s_scans++;
    uint8_t low[CFG_KEY_ROWS];
    for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
        low[r] = down(s[r]);
    }
    s_keys.scan(low, ms, [](uint8_t r, uint8_t c, uint8_t kind) {
        if (kIds[r][c] != CFG_KEY_NONE) {
            push(kIds[r][c], kind);
        }
    });
}

/* The last column read of a scan just landed: the row channel must have written whole scans too. Only judged while the
 * timer is still in that step; after it the next row write has already been counted. */
bool slipped()
{
    const uint16_t at = TIM1->CNT;
    const uint32_t n  = Dma::ch(kRowCh)->CNTR;
    return at >= TIM1->CH2CVR && TIM1->CNT >= at && n % kSteps != 0u;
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

uint16_t scanArr() { return (uint16_t)(timClockHz() / CFG_KEY_STEP_HZ - 1u); }

/* TIM1 as the key scan: CC1 at count 1 -> row DMA, CC2 late -> column DMA, CC4 mid-step -> ADC injected trigger.
 * Both LED outputs forced low. Both scan DMA channels restart at step 0. Called with TIM1 stopped. */
void scanMode()
{
    const uint16_t arr = scanArr();
    TIM1->CHCTLR1      = (uint16_t)(kOcForceLow);            /* OC1 forced low, OC2 frozen compare */
    TIM1->CHCTLR2      = (uint16_t)(kOcForceLow | kOc4Pwm2); /* OC3 forced low; OC4REF rises at CC4: the ADC
                                                                 * trigger is that edge, so frozen mode never fires */
    TIM1->ATRLR        = arr;
    TIM1->CH1CVR       = 1u;
    TIM1->CH2CVR       = (uint16_t)(arr / 8u * CFG_KEY_READ_EIGHTHS);
    TIM1->CH3CVR       = 0u;
    TIM1->CH4CVR       = (uint16_t)(arr / 2u);               /* ADC sample point, away from the row change */
    TIM1->CNT          = 0u;

    /* A frame whose end interrupt runs late leaves a CC1 request waiting in the DMA (ch6 has the same: FP.23), and
     * `ledprobe` leaves a CC2 one. The channel takes it the moment it is enabled: the rows would then run one step
     * ahead of the columns and every key would read as its neighbour. So each channel first runs one transfer into a
     * dummy word with the timer stopped. slipped() checks every scan that this worked. */
    TIM1->INTFR = 0u;
    for (const uint8_t n : {kRowCh, kColCh}) {
        DMA_Channel_TypeDef *d = Dma::ch(n);
        d->CFGR                = 0u;
        d->PADDR               = (uint32_t)(uintptr_t)&s_sink[0];
        d->MADDR               = (uint32_t)(uintptr_t)&s_sink[1];
        d->CNTR                = 1u;
        d->CFGR                = Dma::kDir | Dma::kPlHigh | kP32 | kM32 | Dma::kEn;
    }
    TIM1->DMAINTENR = TIM_CC1DE | TIM_CC2DE;
    (void)TIM1->DMAINTENR;   /* read back: the enable has reached the timer */
    (void)TIM1->INTFR;
    for (const uint8_t n : {kRowCh, kColCh}) {
        if (Dma::ch(n)->CNTR == 0u) {
            s_stale++;
        }
    }
    TIM1->DMAINTENR = 0u;
    Dma::stop(kRowCh);
    Dma::stop(kColCh);

    /* Old flags cleared before any interrupt enable: a TC or HT flag left set would fire at once. */
    DMA1->INTFCR            = Dma::all(kRowCh) | Dma::all(kColCh);
    DMA_Channel_TypeDef *rc = Dma::ch(kRowCh);
    rc->CFGR                = 0u;
    rc->PADDR               = (uint32_t)(uintptr_t)&GPIOB->BSHR;
    rc->MADDR               = (uint32_t)(uintptr_t)s_rowTab;
    rc->CNTR                = kSteps;
    rc->CFGR                = Dma::kMinc | Dma::kDir | Dma::kCirc | Dma::kPlHigh | kP32 | kM32;
    DMA_Channel_TypeDef *cc = Dma::ch(kColCh);
    cc->CFGR                = 0u;
    cc->PADDR               = (uint32_t)(uintptr_t)&GPIOB->INDR;
    cc->MADDR               = (uint32_t)(uintptr_t)s_cols;
    cc->CNTR                = 2u * kSteps;
    cc->CFGR                = Dma::kMinc | Dma::kCirc | Dma::kPlHigh | kP16 | kM16 | kHtie | Dma::kTcie;
    rc->CFGR |= Dma::kEn;
    cc->CFGR |= Dma::kEn;
    TIM1->INTFR     = 0u;
    TIM1->DMAINTENR = TIM_CC1DE | TIM_CC2DE;
    TIM1->CTLR1     = TIM_CEN;
}

/* An LED frame: TIM1 at 800 kHz PWM, DMA ch2 feeds CH1 (key LEDs) and ch6 feeds CH3 (POWER LED) one compare value
 * per bit; the buffers end in two 0 periods so the line is low when ch2 completes. The scan stops for the frame. */
void startFrame(const uint8_t *keys, uint16_t nKeys, const uint8_t *pwr, uint16_t nPwr)
{
    TIM1->CTLR1     = 0u;
    TIM1->DMAINTENR = 0u;
    Dma::stop(kRowCh);
    Dma::stop(kColCh);
    s_inFrame = true;

    TIM1->ATRLR   = (uint16_t)(timClockHz() / CFG_LED_BIT_HZ - 1u);
    TIM1->CH1CVR  = 0u;
    TIM1->CH3CVR  = 0u;
    TIM1->CH4CVR  = 0xFFFFu;                                 /* no ADC trigger during the frame */
    TIM1->CHCTLR1 = (uint16_t)(kOcPwm1 | kOcPe);
    TIM1->CHCTLR2 = (uint16_t)(kOcPwm1 | kOcPe);
    TIM1->CNT     = 0u;
    TIM1->SWEVGR  = TIM_UG;                                  /* compare 0 into both: low first period */

    /* Clear the flags before TCIE goes on: ch2 runs the scan in circular mode, so its TC flag is always set here.
     * Cleared after TCIE, it fired at once and ended every frame after 1 us (bench 12-20: no LED lit). */
    DMA1->INTFCR            = Dma::all(kRowCh) | Dma::all(kPwrCh);
    DMA_Channel_TypeDef *kc = Dma::ch(kRowCh);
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
        DMA1->INTFCR            = Dma::all(kColCh);
        DMA_Channel_TypeDef *qc = Dma::ch(kColCh);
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

/* Half the column buffer full = one scan. Runs the moment the DMA has it. */
extern "C" void DMA1_Channel3_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel3_IRQHandler(void)
{
    const uint32_t f  = DMA1->INTFR;
    DMA1->INTFCR      = Dma::all(kColCh);
    const uint32_t ms = millis();
    if (!s_inFrame && slipped()) {   /* wrong rows: not one key of this scan is right. Counted, shown by `keys` */
        s_slips++;
        TIM1->CTLR1     = 0u;
        TIM1->DMAINTENR = 0u;
        scanMode();
        return;
    }
    if (f & htif(kColCh)) {
        scanDone(&s_cols[0], ms);
    }
    if (f & Dma::tcif(kColCh)) {
        scanDone(&s_cols[kSteps], ms);
    }
    const uint8_t *keys, *pwr;
    uint16_t       nKeys, nPwr;
    if (!s_inFrame && KeyLeds::frameDue(ms, keys, nKeys, pwr, nPwr)) {
        startFrame(keys, nKeys, pwr, nPwr);
    }
}

/* The key LED data has gone out (the line is low): TIM1 back to the key scan. */
extern "C" void DMA1_Channel2_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel2_IRQHandler(void)
{
    DMA1->INTFCR    = Dma::all(kRowCh);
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
        s_probeLeft = Dma::ch(kColCh)->CNTR;
        s_probeAt   = 0u;
        s_probeDone = true;
    }
    Dma::stop(kRowCh);
    Dma::stop(kPwrCh);
    scanMode();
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

/* Rows are released (rung `pins safe`), so a column that reads low is shorted: a held key alone cannot pull it. That
 * column is left out of the scan and reported by verify(); the other keys, the POWER key, the LEDs and the ADC trigger
 * all need the timer below, so it always starts. */
PA_COLD Ladder::Status Matrix::begin()
{
    const uint8_t cols[CFG_KEY_COLS] = {PIN_KEY_COL1, PIN_KEY_COL2, PIN_KEY_COL3, PIN_KEY_COL4, PIN_KEY_COL5};
    for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
        const bool l = digitalRead(cols[c]) == LOW;
        s_keys.dead  = (uint8_t)(s_keys.dead | (l ? 1u << c : 0u));
    }

    /* row words: release every GPIOB row, then pull the one of this step */
    const uint8_t rows[CFG_KEY_ROWS - 1u] = {PIN_KEY_ROW2, PIN_KEY_ROW3, PIN_KEY_ROW4, PIN_KEY_ROW5};
    uint32_t      all                     = 0u;
    for (uint8_t i = 0u; i < CFG_KEY_ROWS - 1u; i++) {
        all |= pinMask(rows[i]);
    }
    s_rowTab[0] = all;   /* step 0: no GPIOB row */
    for (uint8_t i = 0u; i < CFG_KEY_ROWS - 1u; i++) {
        s_rowTab[i + 1u] = ((uint32_t)pinMask(rows[i]) << 16) | (all & ~(uint32_t)pinMask(rows[i]));
    }

    digitalWrite(PIN_KEY_ROW1, LOW);   /* ROW1 held low: the level the SOFT keys are read against */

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

    /* TIM1 drives both LED data pins (forced low between frames), and its compares pace the scan DMA. MOE on, no
     * break, no other output: CH1N/CH2N/CH4 and CH2/CH3 land on matrix, link and ROW1 pins (FIRMWARE-LIST). */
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
    NVIC_EnableIRQ(DMA1_Channel3_IRQn);
    NVIC_EnableIRQ(DMA1_Channel2_IRQn);
    scanMode();
    return Ladder::OK;
}

/* Reads the hardware back: TIM1 scanning with both DMA requests, only the LED outputs on, both channels on. */
PA_COLD Ladder::Status Matrix::verify(char *detail, size_t n)
{
    const uint32_t g     = Hal::irqDisable();   /* one consistent look: an LED frame borrows TIM1 and ch2 */
    const bool     frame = s_inFrame;
    const uint16_t req   = frame ? (TIM_CC1DE | TIM_CC3DE) : (TIM_CC1DE | TIM_CC2DE);
    const bool     timOk = (TIM1->CTLR1 & TIM_CEN) != 0u && (TIM1->DMAINTENR & req) == req &&
                       TIM1->CCER == kCcerLeds;   /* only the two LED data outputs */
    const bool     rowOn = (Dma::ch(kRowCh)->CFGR & Dma::kEn) != 0u;
    const bool     colOn = frame || (Dma::ch(kColCh)->CFGR & Dma::kEn) != 0u;
    Hal::irqRestore(g);
    if (!timOk || !rowOn || !colOn) {
        Fmt::format(detail, n, "TIM1 CTLR1 0x%04x DMAINTENR 0x%04x, DMA ch%u %s ch%u %s", (unsigned)TIM1->CTLR1,
                    (unsigned)TIM1->DMAINTENR, (unsigned)kRowCh, rowOn ? "on" : "off", (unsigned)kColCh,
                    colOn ? "on" : "off");
        return Ladder::FAIL;
    }
    if (s_keys.dead != 0u) {
        Fmt::format(detail, n, "column bits 0x%02x shorted low, left out", (unsigned)s_keys.dead);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "TIM1 + DMA ch%u/ch%u, %u steps/s, ROW1 held low", (unsigned)kRowCh, (unsigned)kColCh,
                (unsigned)CFG_KEY_STEP_HZ);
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

/* Every event goes to the link and to the console. */
bool Matrix::framing() { return s_inFrame; }

void Matrix::task()
{
    /* POWER goes to the H417 as a POWER frame, from Power. The level is read once, after the last edge. */
    s_pwr.task([] { return millis(); }, [] { return digitalRead(PIN_PWR_KEY) == HIGH; },
               [](uint8_t kind) {
                   Power::key(kind, millis());
                   Debug::line("KEY  ", "%-6s id %2u  %s", name(CFG_KEY_POWER_ID), (unsigned)CFG_KEY_POWER_ID, kKinds[kind]);
               });
    uint8_t id, kind;
    while (take(id, kind)) {
        Link::key(id, kind);
        Debug::line("KEY  ", "%-6s id %2u  %s", name(id), (unsigned)id, kKinds[kind]);
    }
}

PA_COLD static void cmdKeys(uint8_t, char **)
{
    Debug::printf("  scans %lu  ghost scans %lu  dropped %lu  events %lu  POWER %s (edges %lu)  LED frames %lu\r\n",
                  (unsigned long)s_scans, (unsigned long)s_keys.ghosts, (unsigned long)s_dropped, (unsigned long)s_wr,
                  s_pwr.down ? "down" : "up", (unsigned long)s_pwrEdges, (unsigned long)s_frames);
    Debug::printf("  last LED frame %lu us (key bits 578 x 1.25 us = 722)  POWER LED bytes left %lu of 27\r\n",
                  (unsigned long)s_frameUs, (unsigned long)s_pwrLeft);
    Debug::printf("  longest LED frame %lu us at %lu ms\r\n", (unsigned long)s_frameUsMax, (unsigned long)s_frameMaxMs);
    Debug::printf("  stale DMA requests %lu  scans out of step %lu  LED frames over 1 ms %lu\r\n", (unsigned long)s_stale, (unsigned long)s_slips,
                  (unsigned long)s_longFrames);
    for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
        Debug::printf("  ROW%u ", (unsigned)(r + 1u));
        for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
            const uint8_t id = kIds[r][c];
            Debug::printf(" %-6s%c", id == CFG_KEY_NONE ? "-" : Matrix::name(id), (s_keys.stable[r] >> c) & 1u ? '*' : ' ');
        }
        Debug::printf("  raw 0x%02x\r\n", (unsigned)s_keys.raw[r]);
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

PA_COLD_DATA const Console::Cmd Matrix::cmds[] = {
    {"keys", "keys: counts, keys down (*), POWER", cmdKeys},
    {"ledprobe", "ledprobe <count> a|b arms a pin readback of the next LED frame; ledprobe shows it", cmdProbe},
};
const uint8_t Matrix::kCmdCount = sizeof(Matrix::cmds) / sizeof(Matrix::cmds[0]);
